# AO-73 · Cedar Park · 31 December 2026

**Fort Worth recorded the complete intended payload `ab3pi`.** The native
receiver recovered word **1004** at UTC address **878279066**. The
[ordinary GUI](pass/original-gui/return.png) displayed the text on replay.
An [independent comparison](pass/compare/result.txt) found all ten transmitted
bits `1111101100` in order, with no padding. The GUI flags interrupted text
as possibly partial. Payload agreement alone cannot authenticate the source,
exclude possible additional words or establish live acknowledgement.

[Listen to 25 seconds](remote/Fort-Worth-111313-UTC-25s.wav) ·
[Listen to the tracked pass](remote/Fort-Worth-111155-UTC-tracked.wav) ·
[Full-band Fort Worth](remote/AO73FW-01.wav) ·
[Full-band North Texas](remote/AO73NTX-01.wav) ·
[Originals and timing maps](remote/README.md) ·
[Reproduce and verify](REPRODUCE.md)

## What happened at the station

All times below are UTC on 31 December. The station displays Central
Standard Time, six hours earlier. The folder name records the prediction
refresh minute. The station used a supervised IC-7100 in Cedar Park, Texas,
with a 70 cm vertical for uplink, a 2 m vertical for downlink and no external
amplifier. The operator reported inefficient antennas and trees in the path.
No calibrated gain, SWR loss or radiated power was recorded.

| Time | Evidence | Interpretation |
|---|---|---|
| 11:07 | [OMM](pass/station-gui/2026-12-31-11_07-OMM.kvn) · [TLE](pass/station-gui/2026-12-31-11_07-TLE.tle) · [geometry](pass/geometry.log) | The prediction updater refreshed the AMSAT bulletin and supplemental CelesTrak data. AO-73 is NORAD **39444**, OMM epoch 30 December 10:45:31.182912111 UTC. Use that entry in the multi-object file. |
| 11:08:30 | [Armed GUI](pass/panel.png) · [preparation](pass/tx-pre.png) | After the earlier “No valid eligible pass” report, the ordinary GUI armed **11:12:03–11:16:49**. No eligibility bypass or new TX code was needed. The original rejection was never isolated. |
| 11:08:36–11:20:21 | [Cedar Park orbit](pass/CP39444.orbit.tsv) | Geometric visibility at the approximate planning point 30.5052° N, 97.8203° W, 240 m. Peak 49.2914° at 11:14:32, slant range 691.962 km, in eclipse. At least 10° from 11:10:46 to 11:18:14. The exact parking position was not measured. |
| 11:11:52–11:12:07 | [Before keying](pass/pre-launch.png) · [launch](pass/launch.png) · [USB status](pass/usb.log) | Capture stopped and playback was prepared. At 11:12:07.008 it was still prepared. At 11:12:07.515 the first RUNNING observation showed 17,280 frames. At 48 kHz that puts playback onset near **11:12:07.155**, about four seconds after the displayed start. This estimates audio timing only. |
| 11:12:25–11:15:55 | [TX](pass/tx.png) · [scheduled message and PTT](pass/tx-running.png) | IC-7100 USB control, USB-D, codec audio, CI-V PTT verified. One public Amateur word, FEC channel 0, 435.142 MHz nominal uplink and 145.958 MHz nominal downlink. Pass use target 270 s, planned DATA 286.72 s, 62.5 Hz spacing, 1.28 s per tone, audio center 1,775 Hz. |
| 11:16:54 | [Release](pass/released.png) · [final station view](pass/station-gui/station.png) | Playback was running at 11:16:53.667 and closed at 11:16:54.175. The station reported “Scheduled TX playback complete · delivery unconfirmed”. The [window identity](pass/station-gui/identity.txt) binds this to PID 1140273, X window 0x2400005, separate from the planetarium instance. |

The [contemporaneous recording notes](remote/recordings.md) report NTP
synchronization and about −3.4 ms host offset during setup. No raw NTP
status sample accompanies that observation. The GUI's “Waiting for FT4/FT8
agreement” is a separate indication. Neither host time nor the agreement
between the estimated USB onset and the fitted 11:12:07.163 arrival resolves
the web receivers' network latency. The independent prediction run rounded
the horizon to 11:08:35–11:20:20. The table uses the one-second grid of the
saved geometry. See [site inputs](pass/geometry.cpp) and the six orbit tables
for the calculation limits.

### Power and drive

The operator requested maximum power. The [running GUI](pass/tx-running.png)
shows **Auto**, a 13 dB reserve and a **19.95 W opening plan**. The standard
Auto curve for this pass rises from about 57% near 20° to 71% at culmination
(24.85 W nominal for the 35 W UHF range), then declines. A 100% courtesy
envelope leaves that separate power curve in effect. No evidence establishes
fixed 35 W operation.

The operator initially saw negligible Po, then approximately 40% and later
above 50%. Both codec playback channels changed from −23 to −12 dB during
the transmission. Elevation and the expected Auto target also changed. These
are operator observations and mixer settings. No time series of measured
forward watts, ALC, reflected power or RF POWER readback survives. Do not
convert the displayed fractions directly to watts. The 05:11:57 CST
AO-73 signal indication preceded TX. See the [drive and meter discussion](../../../../docs/matrix-satellite.md#power-decisions-during-a-pass)
and [earlier bench readings](../../../satellite/Astra-6.3/measurements/ic7100-drive-20261227/README.md)
for the distinction. Verify the paired codec and drive before arming and
budget for radio setup time. This pass cannot calibrate a different setup.

## Which receivers heard it

Both OpenWebRX sites allowed recording and used fixed 145.947 MHz USB,
90–23,000 Hz requested audio passband and 48,000 samples/s. Both cover the
entire observed transmission. They did not cover the whole geometric pass.
The [packet maps](remote/recordings.md) are arrival clocks. The 1st percentile
of arrival time minus cumulative sample time, less an assumed transport
offset, sets each origin. The search allowed ±350 ms. The table gives
estimates, with extra digits retained to reproduce the alignment.

| Site and wire audio | Start–end UTC | Packets / sample frames | Assumed lag · p99–p01 span · longest arrival gap | Result |
|---|---|---:|---|---|
| [Fort Worth PCM16](remote/AO73FW-01.s16) · [map](remote/AO73FW-01.tsv) | 11:10:01.291584–11:20:02.727 | 9,622 / 28,868,900 | 100 · 140 · 562 ms | [One word](pass/replay/fw-full-pass.log), score 10.534723, cutoff 8.908463. Recorded samples crossed the guarded 11:19:52.780067 pass end. |
| [North Texas ADPCM](remote/AO73NTX-01.adpcm) · [map](remote/AO73NTX-01.tsv) | 11:10:00.563083–11:20:19.936 | 14,233 / 29,729,900 | 170 · 649.5 · 2,000 ms | [No DATA](pass/replay/ntx-full-pass.log) in 504.936 s of replay. This search stayed at the +1 kHz prior. RF presence is unresolved. |
| [New Mexico](remote/AO73NM-01.log) | Five connection attempts | 0 / 0 | No audio | All five handshakes timed out. No reception test was possible. |

The [live Fort Worth feed](pass/rx/live-111333.png) joined after the word
had begun. Its [shifter](pass/feed/shift.cpp) started at the current file
end. The waterfall was active but the feed was never byte-verified and
produced no confirmed live receipt. Preserve raw audio independently of GUI
startup and start listening before the opening. West Virginia and New York
were geometry candidates only.

## What the replays established

The [native analysis](pass/replay/README.md) used each receiver's own orbit,
a cold +1 kHz prior and the public 286.72 s calendar. The Fort Worth
correction moved to +2,417.1875, +2,510.9375 and +2,745.3125 Hz. Those values
are observations from this pass. Do not preset them as universal corrections.
The blind search had no expected payload or address. The production
pass-end helper closed the message after real samples crossed its boundary.
No five-quiet-slot completion was observed.

| Test and evidence | Observation | Lesson |
|---|---|---|
| [Original desktop](pass/desktop-replay/README.md) | The station binary recovered `1111101100` at address 878279066 with all five Auto durations on tracked audio. | Manual dials lack the tracking generation for geometric closure. Only about 189 s followed DATA. Five quiet slots require 1,433.6 s. |
| [Rebuilt desktop](pass/original-gui/README.md) | The same recording yielded [text after leaving and returning to Satellite](pass/original-gui/return.png). | Retain a possible interpretation on interruption. Preserve raw bits and indicate the uncertainty. |
| [Noise replacement and separate gap](pass/af-fade/README.md) | With the final 8.883 s of DATA lost in recorded background, a later 15 s overrun left [`ab3pi` visible](pass/af-fade/resumed.png) with the [ten bits](pass/af-fade/info.png). | Continuous audio during a fade and a gap in the sample clock are different tests. Never join words across a gap or treat missing samples as silence. |
| [Direct I/Q controls](pass/interruption/README.md) | A true cutoff at 11:16:45 removed 71,064 samples at 8 kHz. The earlier drain missed. The bounded search recovered 1004, score 10.607916 against 9.831454. Wrong UTC (+31 s) and a 180 s cutoff yielded no DATA. | Only complete observed tones contribute. Recovery is limited to a single public repeated word with at most one repetition missing. It supplies no quiet slots. |
| [Abrupt 1,775 Hz audio cutoff](pass/af-cut/README.md) | **No GUI receipt**. A [separate converter measurement](pass/interruption/measured.log) peaked at 9.459589 against 9.831454 across 5,700 terminal candidates. | Keep the conservative threshold. One recording cannot calibrate false admissions or establish a guaranteed dropout duration. |
| [Moving IF and CI-V replay](pass/tracked-radio/trials.log) | One [positive word](pass/tracked-radio/word.png), an [early survey](pass/tracked-radio/early-survey.png), an [overflow](pass/scheduled/stall.png) and later [intact](pass/full-gui/README.md) and [cut](pass/cut-gui/README.md) misses. | Protect the guarded local pass before the first word. Acquisition with a simulated tracking radio remained inconsistent. This does not qualify live IC-7100 reception. |

The controlled GUI replays used a private clock, display and capture device.
No radio was keyed. Short FIFO writes and incomplete runs are documented
as invalid in the [desktop notes](pass/desktop-replay/README.md). The
[validation notes](REPRODUCE.md) identify the versions, controls and
verified inputs. The [operating guide](../../../../docs/matrix-satellite.md#ao-73-acquisition-in-the-field)
connects these results to other AO-73 passes.

## Archive contents

[SHA256SUMS](SHA256SUMS) covers the archive except itself.
[Observations](observations.tsv) preserves source write times in UTC,
byte counts and hashes for the measurement files. A write time is a filing
timestamp, never a substitute for the station or sample clock. These are
research measurements for comparing weak-signal reception, distinguishing
audio loss from loss of lock and investigating the moving-IF misses.
Keep the original web-radio streams, requested listening copies, timing
and tuning data, negative evidence and experiment methods together.
