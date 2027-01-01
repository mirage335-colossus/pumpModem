# RS-44 · Cedar Park, Texas · 1 January 2027 UTC

**The ordinary Data Pump GUI recovered the one transmitted word, `ab3pi`,
from the Loveland, Colorado web radio.** The receiver [displayed ten
bits](pass/calibrated/shots/020302.png) at UTC address 878304252 and
[showed the text at pass end](pass/calibrated/pass-ended.png). The
[independent text check](pass/results/text-match.txt) matched all ten
bits to the [station's message](pass/station/013148.png). This was a
calibrated, normal-speed audio replay after the pass. The station used a
simplex IC-7100 and could not listen to its own downlink while transmitting.

[40-second audio sample](history/rs44-audio-test.wav) · [Full field report](pass/RECORDING.md) · [Last TX and station recordings](pass/station/pre-close/README.md) ·
[Measurements by second](pass/results/tone-trace.csv) · [Rebuild the chart](REPRODUCE.md#regenerate-the-chart) ·
[Verify and recover the archive](REPRODUCE.md)

## Listen to the pass

The folder name uses the minute of the predicted rise in UTC. At the station
it was **31 December 2026, 19:25:21–19:47:27 CST**. Elevation peaked at
**76.51° at 19:35:58**. Scheduled playback began near 19:31:48.08 and
ended near 19:39:59.62. The first tone is about four seconds into each
502-second listening file. The wider originals include the surrounding band,
other traffic and receiver noise. They are 48 kHz USB audio from OpenWebRX.

| Receiver | Doppler-tracked listening audio | Original coverage and evidence |
|---|---|---|
| Loveland, Colorado | [Colorado WAV](pass/listen/Colorado.wav) | [Raw audio](pass/LV-RS44-1.adpcm) · [packet map](pass/LV-RS44-1.tsv). Full pass. GUI decode on the wideband path. |
| Highland, New York | [New York WAV](pass/listen/New-York.wav) | [Raw audio](pass/NYB-RS44-1.adpcm) · [packet map](pass/NYB-RS44-1.tsv). Entire transmission. Weak expected-tone match. Earlier separate recording also retained. |
| West Virginia | [Orbit-only WAV](pass/listen/West-Virginia-nominal.wav) | [Raw audio](pass/WV-RS44-4.adpcm) · [packet map](pass/WV-RS44-4.tsv). Full pass. Tone match unconfirmed. |
| New Mexico | [C-2](pass/listen/New-Mexico-C-2-candidate.wav) · [C-3](pass/listen/New-Mexico-C-3-candidate.wav) · [C-4](pass/listen/New-Mexico-C-4-candidate.wav) | [All fragments and clocks](pass/results/coverage.csv). Separate streams. The +2290 Hz candidate did not pass the subsequent check. |

All **15 original recordings** retain individual byte and dial maps.
[Coverage](pass/results/coverage.csv) includes retries and short captures
that could not support a listening export. [WAV inventory](pass/results/listening-files.csv)
gives exact frame counts and clipping observations. Use the original audio
and its own timestamps to evaluate tuning. The listening WAVs are filtered
and frequency shifted. Their levels cannot establish absolute RF power.

## What this pass teaches

1. **Protect the whole transmitting site's window.** Auto at Loveland
   [returned to survey](pass/automatic/shots/014027.png) about 117 seconds
   before the last tone. The two sites had different local pass timing.
   Selecting RS-44 V/u explicitly with 480 s pass use covered all 491.52 s.
   The actual [192-tone schedule](pass/reference/actual.tsv) is one native
   UTC opening later than the [provisional schedule](pass/reference/expected-tones-planned.tsv).
   The keyed placements change with the opening.
2. **Keep calibration separate from decoding.** The first 31–37 seconds
   established the [site corrections](pass/snr/frozen-alignments.tsv) using
   the known pattern. In the successful GUI run the Loveland RX trim was
   −2920 Hz, the −2600 Hz default plus that site's −320 Hz residual.
   The GUI received audio and dial feedback with no configured opening or
   supplied text. The [score](pass/calibrated/data/datapump/matrix-passes/pass-1798767015372717-0/events.tsv)
   was 8.88431 against 8.85093. The default-trim 2× run, manually tuned
   audio and static-notch comparisons missed. Multiple conditions changed,
   so this single result cannot isolate the effect of trim or establish
   repeatability.
3. **Check closure separately from the word.** The GUI reported
   “Pass ended · possibly partial text” before five quiet slots could be
   scored. Its [timeline](pass/calibrated/sequence.txt) has a −99 ms
   input timestamp revision but no missing frames during DATA.
   [All 39,945,600 recorded frames](pass/calibrated/complete-frames.txt)
   matched the supplied PCM. The session later logged a capture exception
   and cancellation. Preserve those flags alongside the writer's zero
   missing-block, missing-sample and missing-event counts.
4. **Measure both arcs.** Colorado averaged +13.06 dB in 20 Hz during the
   minute around the peak. No sharp overhead null is evident. At 40–50°
   elevation, with the same modeled 35 W on both arcs, the [ascending and
   descending measurements](pass/results/sections.csv) were +16.53 and
   +0.36 dB. A [two-leg distance calculation](pass/results/range-comparison.csv)
   predicts a 6.27 dB decline. The receiver also saw different elevations
   and the transmitting bearing changed from about 341° to 192°.
   [Five-degree bins](pass/results/directions.csv) and checks excluding
   interference near 435.62939 MHz help compare obstructions. This pass
   cannot separate trees and antenna pattern from satellite rotation,
   polarization, receiver gain or interference.

## Station and provenance

The operator scheduled the public Matrix FSK word in the normal GUI.
The operator reported a vertical for each of 10 m, 2 m and 70 cm and no
external amplifier. The exact parking position was uncertain. The
[planning point and orbit model](pass/analysis/geography.cpp) use Cedar Park
30.5129° N, 97.8187° W and 286 m, with a five-mile station uncertainty.
The plan used 145.969 MHz LSB-D up and 435.636 MHz USB-D down. The
[100% courtesy allowance](pass/plan-courtesy.png) left the Auto elevation
curve intact. The opening setting was 32.5 W nominal and the model reached
50 W. The [370 meter observations per channel](pass/station/pre-close/last-tx.png)
are summarized as uncalibrated extrema. No continuous wattmeter trace exists.

The [NTP samples](pass/clock.txt), [in-pass offset](pass/station/time-and-device.txt),
[orbital elements](pass/2027-01-01-01_15-OMM.kvn), [pass predictions](pass/pass.txt),
[hardware playback trace](pass/station/alsa.tsv) and [GUI completion](pass/station/014003.png)
place the observations in time. The station and replay processes
[used the same binary](pass/calibrated/identity.txt).
The repository revision at collection was
`47ace51fece53920fcf6f486db5e02c090ff5be8`. The binary hash identifies the
executable actually used. No reproducible-build claim is made.

The [methods and controls](pass/snr/README.md) retain early fits, negative
controls and failures. [Receiver monitoring](pass/LV.monitor) records a
request to restore the Colorado preset without acknowledgment. The
[Springville attempt](pass/extra/SV-RS44-20270101.monitor) encountered
server backoff. No recording or confirmed restoration was obtained there.
Capture-time scripts and endpoints are historical evidence. All checks in
[REPRODUCE.md](REPRODUCE.md) work offline.

The earlier [26 December RS-44 field record](../../../satellite/Astra-6.3/measurements/rs44-matrix-20261226/README.md)
and [31 December AO-73 pass](../../AO-73/20261231-1107/README.md) used
different geometry and reception conditions. See the [operating guide](../../../../docs/matrix-satellite.md#rs-44-near-zenith-pass-at-cedar-park)
for the lessons carried forward.
