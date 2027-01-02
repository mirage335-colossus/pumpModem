# What seven satellite recordings tell us about reception

**An interleaved word can survive a deep fade. How the energy is distributed
still matters.** On one SO-131 recording the receiver completed the word
with its last quarter at −6.31 dB in 62.5 Hz. A different experiment
held the total energy of an ISS FM test signal fixed and moved it later
in the word. The steady pattern decoded. The late pattern missed.

[Trial data](summary.tsv) · [Paired measurements and outcomes](summarize.py) ·
[Planning study](../20270101-matrix-admission/README.md) ·
[Operating guidance](../../../docs/matrix-satellite.md#what-the-recordings-establish)

## How much additional noise did each recording tolerate?

The first number is the signal-to-noise estimate **before** additional
noise in the stated receiver bandwidth. The next two columns give the
drop in that estimate after adding noise to the **same** samples. A
successful point means that particular replay delivered the expected
word with physical completion, or a verified page for SONATE-2. A miss
is a tested point. No interval between points was continuously swept.
Each row links to the underlying measurements, with more controls below.

| Spacecraft and sample | Baseline SNR | Loss at a success | Loss at a miss | Evidence and limits |
|---|---:|---:|---:|---|
| [SO-50](../SO-50/20270102-replay/README.md) · Arkansas, Dec 29 · 20.48 s | +5.97 dB / 112.5 Hz | 0.59 dB | 1.95 dB | Tracked projection. Ordinary GUI recovered the original (+5.90 dB) and the noisier success. Four-calendar native check at the miss. |
| [ISS FM](../ISS/20270102-0419/README.md) · North Texas, Jan 2 · 20.48 s | ≈−0.95 dB / 112.5 Hz | Unknown | Already missed | Supplemental timing after failed primary fit. Late evidence of modulation. No blind GUI message or defensible numerical deficit. |
| [SO-131](so131/README.md) · Arkansas, Jan 2 · 20.48 s | +14.28 dB / 62.5 Hz | 13.62 dB | 17.37 dB | Two-calendar native Auto on raw audio. The measurement used historical timing after the primary fit disagreed. |
| [RS-44](rs44/noise/README.md) · Arkansas, Jan 2 · 491.52 s | +12.07 dB / 20 Hz | 5.34 dB | 7.06 dB | One native calendar, completion at set. Also missed at 11.64 dB loss. |
| [RS-44](rs44.md) · Loveland, Jan 2 · 491.52 s | +10.66 dB / 20 Hz | 3.83 dB | Untested on this pair | Five-calendar ordinary GUI, projected tracking and +3 kHz added displacement. Original USB trials used a separate noise estimate. |
| [JO-97](jo97/README.md) · Virginia, Jan 2 · 245.76 s | +5.13 dB / 20 Hz | 3.34 dB | 6.11 dB | Six-calendar native Auto. Ordinary GUI also recovered the original and a 2.02 dB loss. |
| [AO-73](ao73.md) · New Mexico, Dec 28 · 3.072 s | +15.14 dB / 100 Hz at 35 W | 10.76–11.28 dB | Untested above this | Three of three aligned native completions at the strongest setting tested. At 8.75 W (+4.83 dB), only two of three completed around 1 dB loss. |
| [SONATE-2](sonate.md) · Round Rock, Jan 1 · Rapid page | +5.98 dB / 12 kHz | ≈17.14 dB | ≈20.10 dB | Conditional estimate on 23 gateway-reported relays. The corresponding measured median quiet-band rises were 13.51 and 16.41 dB. The original station GUI verified the unsigned page. |

Dates are UTC, December 2026 and January 2027. All Matrix examples use
the public Amateur test word 1004 (`ab3pi`). The reported completions
have no identity guarantee. Most noise levels use common random samples
for comparison. Replays, levels and multiple sites observing one
transmission are correlated. These are individual outcomes, with no
estimated pass-success probability or spacecraft ranking.

## What the GUI and the receiver actually did

* **FM.** [Four ordinary SO-50 replays](../SO-50/20270102-replay/desktop/README.md)
  include a successful Arkansas word at 878207044, scored quiet closure
  at 878207094, the impaired success, a miss with part of the grid
  filtered out and a silent cancelled slot. All four original web
  streams and 42,068 packet rows remain in the [December archive](../SO-50/README.md).
  The raw recovered word had about −3.19 kHz residual error. The fit
  did not steer the blind receiver.
* **ISS FM.** The [station](../ISS/20270102-0419/station/README.md)
  verified PTT and submitted all 983,040 frames at the committed
  opening. The [operator heard sparse voice](../ISS/20270102-0419/station/field-notes.md).
  At North Texas 54 of 57 strong peaks followed the expected Doppler.
  With historical timing, 1004 ranked first among 1,024 on the last
  quarter alone. Its +3.31 dB estimate overstates the whole-word result.
  Neither this ranking nor a carrier establishes message delivery.
  [Ordinary GUI controls](../ISS/20270102-0419/desktop/README.md)
  decoded modeled signals at ±2.3 kHz on Oregon background. The
  [equal-energy controls](iss/README.md) measured +0.696 and +0.694 dB
  in 112.5 Hz for steady and late signals. Both missed when lowered
  another 1.65 dB to about −0.96 dB. A steady weak signal can also
  fail. The live miss cannot be attributed uniquely to a late onset.
* **Wide IF.** The [SO-131 GUI](../SO-131/20270102-0404/README.md)
  recovered the Arkansas recording and separate moving-IF cases near
  −2.41 and +4.59 kHz net error, the former with 2.48 dB loss.
  [JO-97](../JO-97/20270102-0340/README.md) succeeded on original and
  flat-response audio but missed with an HF response used as a proxy,
  even at nominal tuning. Keep both dials following Doppler. Test the
  total residual against the available spectrum, including any
  pre-existing receiver offset. These projections leave the IC-7100
  passband at the actual satellite frequencies uncalibrated.
* **Other waveforms.** [AO-73's longer GUI test](../AO-73/20261231-1107/README.md)
  used a 286.72 s word with different acquisition and completion
  conditions. The short aligned trials do not measure its margin.
  [SONATE-2](../SONATE-2/20270101-2343/README.md) regenerates packets
  for Satellite Tunnel. Its page result applies to that downlink.
  Pooling all 64 played windows, including unreported and potentially
  absent replies, gives only +0.08 dB. That is a different population
  from the 23 identified relays.

## Link planning and distortion

A planning reserve, a received tone SNR and additional noise tolerance
answer different questions. The 6 dB Matrix default at the time of the
study was a requested reserve. The [SO-50 airtime study](../20270102-so50-airtime/README.md)
explains the later 3 dB default and its relationship to these measurements.
The [SO-50 historical Auto reconstruction](../20270101-matrix-admission/fm.md)
estimated −0.16 dB usable word margin for the successful Arkansas
recording. January 2 GUI estimates were 9.5 dB for JO-97, 8.4 dB for
SO-131 and 14 dB for ISS FM. They used planning stations and assumptions
about coverage and relay operation. None constitutes an individual
web receiver calibration. These results support retaining separate
allowances for station losses, acquisition, fades and the requested
reserve. They give no basis for adding a fixed RS-44 bonus or applying
the ISS miss as a universal FM penalty.

The Matrix measurements pool signed target-minus-flank powers and
divide by pooled flank power before conversion to dB. Include fades.
Do not average dB readings, substitute the best second or infer dB from
a search score. Common attenuation of the recording leaves its SNR
unchanged, as the [Arkansas gain controls](rs44/README.md) show.
For a locally flat noise spectrum and contained signal, adding
10 log₁₀(bandwidth in Hz) to SNR gives an equivalent C/N₀ in dB-Hz.
For example, the unmodified Loveland and Arkansas recordings imply
23.58 and 25.08 dB-Hz at 20 Hz. [JO-97's estimates](../JO-97/20270102-0340/analysis/README.md)
change from 18.14 to 21.95 dB-Hz between 20 and 48 Hz. Interference,
drift and imperfect containment limit this conversion. An FM sideband
ratio cannot be treated as the total RF carrier-to-noise ratio.

[SO-50's second sideband](../SO-50/20270102-replay/analysis/README.md)
was roughly 10.3 dB down from the first on the clearest return. FM
generates multiple sidebands even in a linear recording system. The
one-sided web audio, selected filters, automatic gain and competing
signals cannot measure transmitter distortion or delivered deviation.
[Three alternate ISS front ends](../ISS/20270102-0419/demod/README.md)
also missed. These observations cannot separate the uplink, onboard
capture, repeater output, ground antenna pattern, trees and downlink
noise. A downlink noise test does not measure the uplink power needed
for capture.

No achieved SNR margin is assigned to AO-7, TO-108, FO-29 or ISS ARISS.
The ISS FM study above covers the voice repeater only.

### Separate ISS ARISS packet attempt

The [11:02 UTC ARISS UHF pass](../ISS/20270102-1102/README.md) on
2 January supplied no verified Tunnel relay to degrade. It therefore
has no row in the noise-loss table. The [Manual IF controls](../ISS/20270102-1102/desktop/README.md#one-replay-at-a-time)
used new synthetic stripes in recorded background. The −18 dB centered
success is an injection level. It cannot be compared as spare margin
with the [SONATE-2 noise study](sonate.md), which added noise to an
actual decoded Rapid page on the local IC-7100.

## From a result to the original recording

For the four January 2 passes, each web inventory lists the original
streams separately, including reconnects. Use the accompanying packet
map to recover the receiver dial and arrival times. The inventories
count nonempty segments. The station records also identify attempts
that produced no usable samples.

| Satellite | Source data and timing | What to check |
|---|---|---|
| RS-44 | [17 web segments](../RS-44/20270102-0150/web/packets.tsv) · [site notes](../RS-44/20270102-0150/web/README.md) | Compare Loveland and Arkansas separately. Preserve the New Mexico discontinuities. |
| JO-97 | [13 web segments](../JO-97/20270102-0340/web/packets.tsv) · [restore split PCM](../JO-97/20270102-0340/web/README.md) | [63 station views](../JO-97/20270102-0340/station/README.md#displayed-doppler) span preparation, playback and receive tracking. |
| SO-131 | [Three web segments](../SO-131/20270102-0404/web/packets.tsv) · [site notes](../SO-131/20270102-0404/web/README.md) | [50 station views](../SO-131/20270102-0404/station/README.md) preserve the displayed reference changes. |
| ISS FM | [Four web segments](../ISS/20270102-0419/web/packets.tsv) · [site notes](../ISS/20270102-0419/web/README.md) | [63 station views and final closeout](../ISS/20270102-0419/station/README.md) identify the live opening. Use the second North Texas connection for DATA. |
| SO-50 | [16:29 streams and orbits](../SO-50/20261229-1629/recordings/) · [18:07 streams and orbits](../SO-50/20261229-1807/recordings/) | [Replay instructions](../SO-50/20270102-replay/replay/REPRODUCE.md) retain the original, filtered and cancelled cases. |
| AO-73 | [Morning streams](../../satellite/Astra-6.3/measurements/ao73-matrix-20261228/captures/streams.tsv) · [evening sweep](../../satellite/Astra-6.3/measurements/ao73-power-sweep-20261228/captures/capture-inventory.tsv) | The [December 31 GUI recordings](../AO-73/20261231-1107/remote/README.md) are a different waveform and pass. |
| SONATE-2 | [Station IF and event log](../SONATE-2/20270101-2343/station/pass-1798847014828474-0/) · [web coverage](../SONATE-2/20270101-2343/web/coverage.tsv) | Match the [96 scheduled keys](../SONATE-2/20270101-2343/field-timeline.tsv) to the [gateway reports](../SONATE-2/20270101-2343/gateway.md). The sensitivity measurements use the station IF. |

For JO-97, SO-131 and ISS, the original screenshots in each `station/`
directory correspond one for one to the six-digit UTC entries in
`observation.log`. Together the three passes have 176 timed views,
20 web segments, 391,122,506 audio bytes and 229,125 packet records.
Their [common station executable](../JO-97/20270102-0340/station/binary.sha256)
was also used for the new SO-50 desktop replays. The [RS-44 GUI
record](../RS-44/20270102-0150/desktop/README.md) identifies its own build.

## Verification and retention

From this directory run

```sh
set -eu
sha256sum -c --quiet SHA256SUMS
python3 summarize.py | cmp - summary.tsv
```

The 57 rows include selected originals, paired measurements and separate
synthetic controls. Empty penalty cells identify cases without a
corresponding measured baseline. The individual studies retain the other
receiver inputs, measurement variants, failed fits, expected-positive
misses, logs and reproduction commands. The collector reads numerical
results and checks receipt consistency. Native programs perform the
signal processing. Original recordings are referenced in their own
studies to avoid duplicates. Retain these data for receiver and link
model validation. Regenerate temporary PCM, profiles and diagnostic
programs only for reproduction. The exact station executable is retained
locally with its hash in the studies. The modified build has no verified
byte-identical rebuild from a clean checkout.
