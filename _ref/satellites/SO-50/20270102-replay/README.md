# SO-50 · Replaying the December 29 field recordings on January 2

**The ordinary GUI recovered `ab3pi` from the original Arkansas 18:07
pass. It also recovered it with additional noise in a moving-IF replay.**
The earlier Arkansas 16:29 B recording lost part of the tone grid at
the USB filter and produced no message in the same GUI. A slot cancelled
before DATA produced no false message.

[Original recordings and observations](../README.md) ·
[Desktop evidence](desktop/README.md) · [Native decisions](results/README.md) ·
[Tone and distortion measurements](analysis/README.md) ·
[Rebuild the inputs](replay/REPRODUCE.md)

## Ordinary desktop versus historical transmission

The original IC-7100 transmissions were made on **29 December 2026 UTC**.
The [16:29](../20261229-1629/README.md) and [18:07](../20261229-1807/README.md)
station studies document the historical controller, activation attempts,
PTT and restored radio. These were historical field transmissions outside
the current desktop transmit queue. This study sent nothing on air.

We opened the receiver's saved-pass files through **Replay pass** in
an isolated copy of the ordinary GUI used for the January 2 JO-97,
SO-131 and ISS passes, SHA-256
`876bbe7efe645111843e75d0dc4246f70935af4f5eeba306ebc9b82ffa68af52`.
It ran all four [production Auto profiles](replay/session.txt) with
word lengths 20.48, 5.12, 147.456 and 12.288 s. Every excerpt begins
24 s before the known public opening. The receiver receives the packet
clock, site orbit, commanded dials, public profiles and recorded samples.
No message, fitted carrier, fitted lag or expected address steers the
receiver. In particular, the historical −3187.5 Hz carrier measurement
did not enter acquisition.

| GUI input | UTC on December 29 | Observed outcome |
|---|---|---|
| [18:07 A original](desktop/AR-1807A-raw-gui.png) | 18:13:46.112 | `ab3pi` at **878207044**, scored completion **878207094** |
| [18:07 A tracked and impaired](desktop/AR24-n1-gui.png) | Same recording | Same bits and completion |
| [16:29 B original](desktop/AR-1629B-raw-gui.png) | 16:36:35.456 | No message |
| [18:07 B cancelled](desktop/AR-1807B-raw-gui.png) | 18:16:15.616 | No message |

The positive results include the scheduled two-look 20.48 s word and
five scored quiet observations. The display labels FEC 0 as **Possible
text**. It provides no authentication. Repeated processing of one return
counts as one on-air observation. The [native trials](results/trials.tsv)
also check the Arkansas A and B clips from 16:29, New York B, the
tracked 18:07 input, a gain control, extra noise and incorrect UTC.
These native receipts complement the [GUI screenshots](desktop/status.tsv).

## How much noise did the receiver tolerate?

[The original Arkansas stream](../20261229-1807/recordings/) followed
the downlink with a dial about 5 kHz below prediction. All 640 upper
sideband holds were present. The whole-word excess SNR in 112.5 Hz
was +5.90 dB. The [tracked projection](replay/receipts/AR-1807A-0.log)
moved the dial with Doppler and assumed flat gain. It measured +5.97 dB.
The public scout searches ±6500 Hz around a −1000 Hz displacement
from the predicted upper-sideband reference. Its initial +1000 Hz prior
returns to nominal. A software search interval cannot restore any signal
that fell outside the original filter.

| Paired tracked input | Whole 20.48 s | First 14.336 s | SNR loss over the whole word | Native result |
|---|---:|---:|---:|---|
| Gain control | +5.97 dB | +9.64 dB | 0 dB | Complete |
| Nominal +1 dB background | +5.37 dB | +8.65 dB | **0.59 dB** | Complete |
| Nominal +3 dB background | +4.02 dB | +6.65 dB | **1.95 dB** | Miss |

Differences use unrounded [linear-power measurements](analysis/summary.tsv).
The first 448 holds lost 0.99 and 2.99 dB respectively. Crossing
interference increased the measured background late in the word. The
same added noise therefore caused a smaller change in the whole-word
estimate. The [earlier two-profile trials](../20261229-1807/sensitivity/README.md)
completed three out of three at the lower nominal level and none of
three at the higher. Neither set calibrates a universal margin or the
separate uplink capture threshold.

## Impairments and practical limits

* From 14.336 to 17.408 s, target power did not exceed the flanks. The
  last 96 holds gave +1.56 dB. Quoting the illustrated +11.01 dB second
  would overstate the whole-word estimate by 5.11 dB.
* [Earlier USB filtering](analysis/README.md#earlier-partially-filtered-words)
  left fully measurable target and background windows for only 116/640
  and 226/640 Arkansas positions. The latter subset gave +8.23 dB
  despite the GUI miss. Earlier guided recovery used information that
  was absent in the blind replay. Keep enough spectrum below the
  predicted FM carrier to capture the whole grid and its uncertainty.
* No recovered sample reached 99% of full scale in the four measured
  radio words. FM itself generates additional sidebands. The second
  upper sideband had about 10.3 dB less excess power than the first
  on 18:07 A. The one-sided recording and changing interference do
  not separate modulation, filtering, AGC, codec artifacts or hardware
  distortion. There is no calibrated deviation or radiated power
  measurement.

The six [regenerated cases](replay/verification.log) matched all 18
recorded file hashes. All 32,208,000 raw sample comparisons matched
the decoded web streams exactly, including overlapping intervals.
The [noise and measurement procedure](analysis/README.md) and
[private harness](harness/harness.md) rebuild the remaining controls
and preserve the failed predictions. Keep the original stream archives
and these derived data for blind acquisition and link planning. Rebuild
large PCM copies, temporary programs and isolated GUI profiles only
when verifying the study.
