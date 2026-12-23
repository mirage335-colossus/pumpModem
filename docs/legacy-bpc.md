# BPC time signal reception

BPC broadcasts Chinese standard time on 68.5 kHz. The Legacy decoder
accepts an 8 kHz mono audio stream containing a frequency-shifted carrier.
For the app, use USB with a 67.5 kHz dial to produce a 1000 Hz beat.
This falls within the IC-7100 nominal coverage. Antenna performance,
sensitivity and the audio path at LF are unmeasured. The 500 Hz beat
used by the standalone recording test is specific to that recording.
Recreate the decoder after an audio discontinuity.

The decoder combines short coherent measurements into 10 ms bins and
searches nearby beat frequencies across ±60 Hz. Synthetic cases exercise
46 Hz of detuning in each direction. It interprets the reduced
amplitude at the start of each second as a 100, 200, 300 or 400 ms symbol.
Each frame covers 20 seconds. It checks both even parities, the reserved
symbol, date, weekday and time ranges, then requires two consecutive frames
with consistent UTC and sample spacing. China standard time is converted
to UTC. The reported sample count refers to the detected frame leading edge
from stream start, including the decoding delay in the sense that the edge
is reported retrospectively. No system clock is changed.

Reception is unauthenticated. The detector assumes a stable audio carrier,
continuous sampling and a discernible AM envelope. Strong interference,
receiver AGC, fading, frequency drift and uncertain propagation or audio
latency can prevent decoding or bias timing. It searches a 10 ms grid and
does not compensate for receiver or propagation delay. Years are interpreted
as 2000–2099. Two-frame confirmation adds at least 40 seconds of startup
latency. The decoder does not implement the proposed spread-spectrum signal.

## Sources and checks

The frame layout follows the published [Chinese patent CN1667528A](https://patents.google.com/patent/CN1667528A/en).
The [protocol analysis](https://nacldragon.top/2025/BPC/) provides a readable
description and worked example. Its interpretation was cross-checked against
the recording below. The native tests cover the published example, date
rollover, different audio carriers, noise, arbitrary block boundaries,
incorrect parity, an inconsistent weekday, a wrong carrier, silence and
incomplete confirmation.

An independent over-the-air example is [Solntse332's BPC recording](https://commons.wikimedia.org/wiki/File:10-Jan-2026,_16h34m39s_-_16h35m21s,_BPC_68.5kHz,_Received_in_Jinan,_Shandong,_China.oga),
available under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
The source describes a 500 Hz frequency shift. The original Ogg SHA-256 is
`ea1c98f157a8a360a94cb36e45102b7c1c52215166dc4197b9a9233c36d9c594`.
For a local check it was decoded to 32 kHz mono float and downsampled to
8 kHz by averaging consecutive groups of four samples. The native decoder
reported 2026-01-10 08:35:00 and 08:35:20 UTC, consistent with the recording
description. The first frame was withheld for confirmation. This is one
recording, not a general field-performance qualification. No recording or
derived audio is distributed in the repository. If redistributed, preserve
the attribution and license and identify any modifications.
