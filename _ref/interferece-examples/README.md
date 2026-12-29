# Repeating shortwave interference · 29 December 2026 UTC

[Two-minute lossless wide IF](ic7100-20261229T062929Z-10136000Hz.flac) ·
[Measurements and long-distance detection study](../../_appraisal/interference-examples/README.md)

The receiver captured **77 broadband bursts about 1.548 s apart** at a
10.136 MHz dial setting. The first starts about 0.964 s into the file.
Typical duration was about 100 ms. The recording establishes what reached
this receiver. It does not identify the source, its radiated power, its
distance, or whether the disturbance entered via the antenna.

## Acquisition

| Item | Observation |
|---|---|
| Hardware | Icom IC-7100, USB Audio CODEC (TI/Burr-Brown 08bb:2901) on the same USB hub as the radio's two identified CI-V serial interfaces |
| UTC interval | Host timestamps bracketing the recording command, 06:29:29.112960 to 06:31:29.170089. No UTC calibration of the first sample |
| RF and IF | 10,136,000 Hz dial, FM FIL1, DATA off, ACC/USB Output Select IF, nominal 12 kHz real IF. A higher RF frequency gives a higher IF |
| CI-V readbacks | Selected mode/data/filter 05 00 01, output 01, IF level 01 28 (BCD 128/255), squelch gating 00, preamp 01, attenuator 00, RF gain 02 55, AGC selection 01, RIT off, NR and auto notch selections 01, VOX off, RX at both ends |
| Sample format | 48,000 frames/s, two interleaved signed 16-bit channels, 5,760,000 frames, nominal 120.000 s. FLAC preserves both channels. Treat channel 0 as real IF, without interpreting the pair as I/Q |
| Integrity | Direct ALSA hardware input, no mixer or resampling, 23,040,000 raw bytes. No ALSA xrun reported with fatal errors enabled. Peak absolute counts 7,709 and 7,752, zero samples at either PCM rail. This does not rule out analog overload, gain changes or unreported sample loss |

A preliminary check with USB sideband selected showed the repeating events
through a narrower passband. For the archived recording only the selected
mode was temporarily changed to FM FIL1, as in the
[project's measured WideIF configuration](../../docs/matrix-satellite.md#automatic-matrix-reception).
The USB output was already set to IF. CI-V readback confirmed the unchanged
dial and the restoration of USB FIL1, DATA off and the original AGC selection
after capture. No PTT, playback, transmit or tuning commands were issued.
Settings describe the radio readbacks. They do not establish which processing
affects the IF tap. The [IC-7100 full manual, section 2](https://www.icomamerica.com/api/download.php?fl=JTJGdXBsb2FkcyUyRnN1cHBvcnQlMkZtYW51YWwlMkZJQy03MTAwX0VOR19GTV81LnBkZg%3D%3D&post_id=2288#page=36)
describes the 12 kHz IF option. The digital levels are uncalibrated.

```sh
arecord --fatal-errors -D hw:CARD=CODEC,DEV=0 -f S16_LE -r 48000 -c 2 -t raw -d 120 -v wide.s16le
```

The FLAC was encoded with libsndfile 1.2.2. Every decoded sample was compared
with the original stream before the temporary raw copy was retired. Keep the
lossless recording for timing, spectral and waveform reanalysis. Reproducing
the experiment from a list of detected events would omit the noise controls
and any missed or unrelated events.

| SHA-256 input | Digest |
|---|---|
| Archived FLAC | `40cf6cf51c971e037a093dfcf01e0a74380e6e58be69a289f04df2195ad078aa` |
| Decoded interleaved signed 16-bit little-endian PCM, no header | `a8e9156241ac5fd254284efe60303eb42e157382a1859a1fb14ccf211cd34b02` |
