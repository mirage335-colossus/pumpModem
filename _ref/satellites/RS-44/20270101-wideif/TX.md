# Reconstructing the RS-44 GUI transmission

The historical RF evidence is the [station record](../20270101-0125/pass/RECORDING.md#what-the-station-did). The regression in [matrix_rs44_tx.hpp](../../../../tests/matrix_rs44_tx.hpp) reconstructs the public GUI actions using the recorded orbit, Cedar Park coordinates and the current 6 dB operating reserve. It supplies a private dated clock, memory-only serial transport and a PCM sink to the ordinary live Matrix controller. It uses the same scheduling, preflight, modulation and completion path as the desktop application.

The input is lower-case `ab3pi`, Public Amateur and FEC 0. The original coordinates are 30.5129° N, 97.8187° W, 286 m with five miles of location uncertainty. The [archived 01:15 UTC orbital publication](../20270101-0125/pass/2027-01-01-01_15-OMM.kvn) is imported through the GUI. The control operator selects RS-44 and Track Matrix, keeping Pass use, antenna gain and transmit power on Auto, with Auto (Avoid Fragile) courtesy and the current 6 dB reserve. Auto selects the original 491.52 s public DATA duration on this geometry. The forecast admits the complete physical path before playback.

A Transmit click at 01:31:46 UTC tests the historical pass while it is already visible. The production planner must book the 01:31:46.048 window and the native audio scheduler must choose 01:31:48.096 UTC for DATA, ordinal 878304252. That is the opening identified by the recorded CI-V and PCM observations. The test sink advertises the normal preflighted provider lead of 0.75 s and consumes the finite waveform without physical sample pacing.

The independent scoring side loads the [original 192-tone reference](../20270101-0125/pass/reference/actual.tsv). The observer consumes the original tone list independently of the message entered through the GUI. For every 2.56 s placement, the scorer examines 4,096 PCM samples centered in the flat tone interior. The expected USB downlink offset corresponds to the same signed audio offset on the inverting RS-44 uplink. With the current stepped-uplink placement, the transmit AF center is 1,531 Hz. Correlation checks the original sequence and a 0.7-amplitude DATA envelope through every placement. Separate checks cover the exact native DATA ordinal, 23,592,960 emitted frames, LSB-D split, confirmed PTT, four elevation-dependent Auto-power settings, return to receive, draft consumption and absence of a second playback.

This test reconstructs software output and radio commands. The actual historical hardware timing and received RF remain represented by the original station observations and web-radio captures. The new default can select other bookings when scheduled at another time. This reconstruction clicks during the historical window and checks the exact native opening chosen by the current default path.

## Doppler readbacks during keyed playback

The follow-up rehearsal checked the addressed CI-V frequency registers
on the simulated radio while the 48 kHz PCM sink was running. Each
checkpoint waited for both dials to agree within 1 Hz of separately
computed RF targets and for the requested power to be confirmed.
The fixture decoded each five-byte BCD register. It rejected changes
of VFO selection or split state during keyed audio.

| Nominal elapsed DATA time (s) | Cedar Park RX VFO (Hz) | TX VFO (Hz) | Nominal W |
|---:|---:|---:|---:|
| 0 | 435638659 | 145968216 | 33 |
| 160 | 435635097 | 145969411 | 41 |
| 300 | 435629509 | 145971283 | 50 |
| 480 | 435625045 | 145972778 | 35 |

The checkpoints occur at the first playback block reaching each time.
The downlink target is 435633400 × q − 1650 Hz. The inverting uplink
uses 145969000 / q + 1531 Hz at the midpoint of each 0.2 s step.
Here q is the one-way Doppler factor at the corresponding station time.
These are split-mode dials at the transmitter. The moving IF replay
uses a separate Loveland prediction and the 12 kHz IF path.
All 192 tone interiors again matched. No physical CI-V port was used.

From a Linux development build, run the focused selector after rebuilding its target.

```sh
cmake --build build/dev --target test_satellite_live --parallel 2
build/dev/test_satellite_live --rs44-archive
```

The clock and hardware providers are test inputs. All modem work remains in the native application implementation. No radio endpoint is opened.

The reconstructed GUI test passed with the current implementation. An initial Auto booking offered the original 491.52 s DATA duration. Cancelling that offer retained `ab3pi` and emitted no PCM. A second click kept Auto selected and exercised the complete historical playback. The test starts its private clock at 01:31:06 and establishes the full default receive bank before advancing to the 01:31:46 click. In the observed run, the listener was ready at 01:31:28.122414. The 35 s startup allowance belongs to this offline fixture.

| Observable output | Result |
|---|---:|
| Native DATA UTC | 2027-01-01 01:31:48.096 |
| DATA ordinal | 878304252 |
| PCM frames | 23,592,960 at 48 kHz |
| Archived placements matched | 192 of 192 |
| Lowest normalized coherent energy fraction | 0.996788 |
| Measured tone amplitude range | 0.697752–0.702186 |
| Confirmed nominal Auto settings during DATA | 33, 41, 50, 35 W |

The check examined 786,432 tone-interior samples across the whole supplied waveform. A finite interior window explains the small coherent-energy and amplitude variation around a pure 0.7-amplitude tone. All four drive checkpoints waited for the fake radio's acknowledged frequency and power settings before playback continued. The ordinary TX journal confirmed a complete, keyed, uncancelled waveform at the historical address and frame count. The controller consumed the draft and did not play it again.

The PCM sink processes the 491.52 s waveform faster than physical time. It advances the private clock with the sample cursor and pauses at the drive checkpoints so GUI control and serial acknowledgement can be verified. These observations establish the software's dated output and command behavior. They do not measure DAC pacing, RF output, antenna efficiency or delivery. The archive's original recordings retain those physical observations and their limits.

An earlier controlled reconstruction selected the explicit 480 s floor and produced the same DATA opening, all 192 placements and all four drive settings. Its first attempt to require the full Auto listener within 12 s did not establish readiness. A separate 1× progressing-clock experiment established Auto after 21.98 s under concurrent local work and completed the default playback. Its 42.602 s elapsed duration included an intentional wait for the click, and it consumed 13.081 s user CPU plus 0.724 s system CPU with a 143,904 KiB reported peak RSS. These timings describe the test provider and machine load. They do not establish complete receiver throughput or isolate a frozen-clock defect. The maintained test removes the deliberate wait and checks the full Auto playback.
