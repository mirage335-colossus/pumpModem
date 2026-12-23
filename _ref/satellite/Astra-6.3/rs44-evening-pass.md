# RS-44 downlink over Cedar Park, 23 December 2026 UTC

At 7:55 p.m. CST on 22 December the station heard K4YYL call AB3PI three
times and NF3R call CQ once. **This test did not transmit.** K4YYL sent
a grid, without a signal report. The calls preceded the attempted reply.
The reason for those calls is unknown. Keep them separate from the
[two-way contacts earlier that day](rs44-morning-pass.md).

## Recorded FT4 slots

| Start UTC on 23 Dec | Decoded text | Audio frequency in the isolated replay | Predicted elevation near message midpoint |
| --- | --- | ---: | ---: |
| [01:55:22.5](measurements/rs44-20261223-utc/261223_015522.wav) | `AB3PI K4YYL EM84` and `CQ NF3R FN20` | 2,208 and 1,893 Hz | 16.6° |
| [01:55:37.5](measurements/rs44-20261223-utc/261223_015537.wav) | `AB3PI K4YYL EM84` | 2,198 Hz | 15.5° |
| [01:55:52.5](measurements/rs44-20261223-utc/261223_015552.wav) | `AB3PI K4YYL EM84` | 2,208 Hz | 14.3° |

The continuous detector estimated NF3R at **−12.8 dB** referenced to
2,500 Hz, with a diagnostic envelope of −15.6 to −9.1 dB. That envelope
reflects alternate noise estimates, not statistical confidence limits.
There was no reliable level fit for K4YYL. The relative stability of its
three calls after tracking is consistent with RS-44. The texts and the
[estimated levels](ft4-received-levels.md) cannot identify the spacecraft
independently, measure the ionosphere or calibrate absolute sensitivity.
No FT8 message was recovered in this short capture.

## Acquisition and replay

The IC-7100 used USB-D and its built-in USB audio interface with the
station's 70 cm vertical. A native field driver used the production
[radio controller](../../../src/satellite/rig.cpp) for receive only.
The site estimate used 265 m elevation. Slant range increased from
2,881 to 3,200 km, with elevation falling from 17.8° to 13.4°.
The [dial trace](measurements/rs44-20261223-utc/dial.csv) records requested
frequencies and predicted geometry at the command times. These are not
measurements of the local oscillator.

The tracking input was the [SatNOGS GP record for 44909](https://db.satnogs.org/api/tle/?norad_cat_id=44909).
The epoch in the [refreshed AMSAT fallback](compiled-catalog.md) is
0.864 ms later. The orbital terms agree at the displayed precision.

```text
1 44909U 19096E   26356.34092061  .00000036  00000-0  92483-4 0  9997
2 44909  82.5202 214.6729 0218388  64.5499 297.8023 12.79750970326419
```

The receive dial was `round((435612000 − 2600) × (1 − range_rate_km_s / 299792.458))`
in Hz. It moved from 435,601,785 to 435,601,513 Hz. This particular
search placed the dial 900 Hz below the 435.610300 MHz satellite-frame
reference in the [earlier field test](rs44-auto-field.md). The higher
audio frequencies here do not justify changing the transponder trim.

The system reported NTP synchronization with about 3.5 ms offset. The
timestamp 1797990910.287995169 was taken just before starting the
59-second, 48 kHz stereo PCM capture. USB and process startup latency
were unmeasured. The three files retain the first channel after continuous
48 to 12 kHz conversion with the native resampler. Each contains 90,000
PCM16 samples starting at the rounded sample offset of its nominal slot.
Filenames truncate the half-second. No second Doppler correction is needed.

* The [Legacy replay](calculations/rs44-ft4-wav.cpp) recovered all four
  messages in ordinary search from the isolated slots. The
  [satellite detector regression](../../../tests/test_satellite_detector.cpp)
  checks the same texts, timing and deduplication. With the test built,
  run `ctest --test-dir build/dev -R '^satellite_detector$' --output-on-failure`.
* In a separate replay, feed 100 ms blocks starting at the capture time,
  with zero additional slope and intensive search enabled. Leaving all
  historical work until the end yielded three messages, missing the first
  K4YYL call. Servicing `replay_ft()` while `ft_pending()` between input
  blocks recovered four. The first K4YYL call came from historical search.
  The [detector](../../../src/gui/satellite_detector.cpp) rotates overlapping
  30-second buffers. The [live monitor](../../../src/satellite/monitor.cpp)
  services history when the fresh audio queue is empty. A late drain
  cannot recover expired audio.
* The same three-versus-four result was reproduced with only the linked
  clips. Insert each in 59 seconds of 12 kHz silence at sample
  `round((slot_unix_s − 1797990910.287995169) × 12000)`. This checks
  window alignment and processing order. Silence outside the clips does
  not reproduce the full RF environment or demonstrate real-time capacity.

## Why the outbound test failed

Initial access was delayed by an execution approval timeout and existing
GUI ownership. After the capture, the GUI reclaimed the radio before a
reply could key. The independent test stopped and its retry expired.
For an attended experiment, establish one controller **before acquisition**.
Use Stop tracking or Map only in competing sessions and check that both
CI-V and the USB audio capture interface are available. Keep one owner
through the receive and reply windows. Changing device permissions cannot
resolve contention between controllers.

The remote receiver's web page was reachable but there was no stable
independent audio stream. The PSK Reporter query for AB3PI as sender
returned no reports in the preceding hour through 01:56:44 UTC.
Neither observation establishes an outbound failure at a given power.
No Matrix test was sent. There is no paired local RF measurement and
remote reception from which to infer uplink loss, relay gain or available
downlink margin. This run supplies no basis for raising Auto power.
