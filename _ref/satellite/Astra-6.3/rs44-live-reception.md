# RS-44 candidate FT4 reception

During a 21 December 2026 UTC pass in Central Texas, the IC-7100's USB audio contained three consecutive standard FT4 CQs reporting grid DM13. Data Pump's native detector recovered the same message, `CQ WM6Y DM13`, at approximately 04:47:47.981, 04:48:02.984 and 04:48:17.978 UTC when supplied a predicted Doppler slope. The corresponding uncorrected native replay found no FT4 events. WSJT-X `jt9` also found no messages in the uncorrected slot search. A separate drift-corrected `jt9` replay of the retained middle slot recovered the CQ.

These were general calls. They do not establish a reply, an addressed contact or a successful transmission from this station. The three repetitions are correlated observations of one apparent sender. The spacecraft association is supported by frequency and slope agreement, but is not authenticated by the message. The received signal could have another explanation. No absolute RF calibration or spacecraft telemetry was available for this attribution.

The [OscarWatch pass page](https://www.oscarwatch.org/spots/passes/1362), retrieved at 04:56 UTC, also lists WM6Y in DM13 as copied by WT0DX during its RS-44 window of 04:47–04:50 UTC. This is useful corroboration from a separately reported reception. The site describes [satellite spots](https://www.oscarwatch.org/docs/satellite-spots) as client-submitted decodes tagged with a satellite. The tag and reported grid can be wrong, and the report supplies no independent raw RF recording for this comparison. OscarWatch states that spots are operating aids and do not confirm QSOs. Its page showed no decoded exchanges for this pass. The report may expire after the site's retention period.

## Orbit and geometry

The [AMSAT RS-44 plan](https://www.amsat.org/two-way-satellites/rs-44/) lists an inverting 145.935–145.995 MHz LSB/CW uplink and 435.610–435.670 MHz USB/CW downlink. The [AMSAT element file](https://www.amsat.org/tle/current/nasabare.txt) used for the observation contained the following pair. The live file changes.

```text
1 44909U 19096E   26354.85551647  .00000034  00000-0  82694-4 0  9992
2 44909  82.5202 215.6597 0218417  68.0069 294.4082 12.79750881326226
```

The following approximate calculation uses the public Cedar Park TX preset at sea level and the center of the reported four-character grid DM13 at sea level. The grid spans 33–34° N and 118–116° W. The reported grid does not establish the sender's actual location. The original station's coordinates and antenna height differed slightly from the public preset.

| UTC midpoint | Receiver elevation | DM13 center elevation | Predicted downlink slope | Predicted slope with fixed ground uplink | Native fitted slope |
|---|---:|---:|---:|---:|---:|
| 04:47:47.981 | 6.32° | 35.02° | −15.22 Hz/s | −5.64 Hz/s | −15.31 Hz/s |
| 04:48:02.984 | 6.24° | 34.28° | −15.03 Hz/s | −5.86 Hz/s | −14.80 Hz/s |
| 04:48:17.978 | 6.13° | 33.43° | −14.81 Hz/s | −6.09 Hz/s | −15.02 Hz/s |

The downlink slope is `−f_down × range_acceleration / c`, using a centered one-second difference of range rate. For the fixed-ground model, the inverting uplink adds approximately `f_up × sender_range_acceleration / c`, with `f_up ≈ 145.993492 MHz`. The model neglects small second-order terms and assumes constant transponder translation. The closer agreement with the downlink-only slope is consistent with a sender compensating the uplink. Sender tuning, oscillator drift, translator drift and the true position remain unknown.

## Across the receiver's dial changes

The serial readbacks and a decision-directed check of the decoded FT4 waveform give the following approximate values. The check used a −15 Hz/s slope, searched the lowest tone in 2 Hz steps and allowed timing adjustment up to 60 ms for the first slot and 6 ms for the others. It multiplied the real audio by the conjugate of the known complex FT4 waveform and summed squared coherent amplitudes over individual symbols. Its precision is limited by the recording clock, radio frequency and fitted timing. The first tone in the first slot lay near the lower edge of the audio passband.

| UTC midpoint | USB dial Hz | Lowest audio tone Hz | Received RF Hz | Inferred spacecraft-frame tone Hz |
|---|---:|---:|---:|---:|
| 04:47:47.981 | 435610353 | 124 | 435610477 | 435611508 |
| 04:48:02.984 | 435609227 | 1024 | 435610251 | 435611509 |
| 04:48:17.978 | 435609004 | 1024 | 435610028 | 435611510 |

For USB, add the audio tone to the dial frequency. Divide by `1 − receiver_range_rate / c` to estimate the spacecraft-frame frequency. Positive range rate denotes recession. The three inferred frequencies agree within a few hertz despite the dial changes, and lie in the published passband. This is a useful consistency check on a candidate relay. It cannot rule out coincident signals or establish the absolute orbit accuracy. The matched-waveform check used the decoded message and is not a blind detection.

## Replaying the middle slot

The retained [7.5-second WAV](measurements/261221_044800.wav) contains mono 12 kHz signed 16-bit PCM. Its nominal slot begins at 04:48:00 UTC. It was resampled from the USB recording without drift correction. Its SHA-256 is `a256d186ae78558867643d1a9021968fba362b7db7769c604dd6697f78337f93`. The longer recording and full serial log are not retained.

From the repository root, with the native development libraries built, run

```sh
g++ -std=c++20 -O2 -Iinclude _ref/satellite/Astra-6.3/calculations/rs44-replay.cpp \
  -Lbuild/dev -ldatapump_satellite -ldatapump_legacy -ldatapump_legacy_ftx \
  -ldatapump_legacy_sqi -o /tmp/rs44-replay
/tmp/rs44-replay _ref/satellite/Astra-6.3/measurements/261221_044800.wav -15
/tmp/rs44-replay _ref/satellite/Astra-6.3/measurements/261221_044800.wav 0
```

The first run reports one FT4 grid event near 04:48:02.984 at 1023 Hz, centered on 33.5° N, 117° W. The second reports zero FT4 grid events. The detector reports the grid, not the full message. The slope is a selected hypothesis, so this is a conditional replay.

To check the message with WSJT-X, use separate empty working directories and a local copy of the WAV. The replay program's `--warp` operation removes a −15 Hz/s linear drift about the 3.75-second midpoint using a quadrature approximation. It leaves the nominal frequency at that midpoint unchanged.

```sh
work=$(mktemp -d)
mkdir "$work/raw" "$work/drift"
cp _ref/satellite/Astra-6.3/measurements/261221_044800.wav "$work/raw/"
/tmp/rs44-replay --warp "$work/raw/261221_044800.wav" "$work/drift/261221_044800.wav"
(cd "$work/raw" && OMP_NUM_THREADS=1 jt9 -5 -p 7 -w 0 -m 1 -f 1023 -F 80 \
  -a "$PWD" -t "$PWD" 261221_044800.wav)
(cd "$work/drift" && OMP_NUM_THREADS=1 jt9 -5 -p 7 -w 0 -m 1 -f 1023 -F 80 \
  -a "$PWD" -t "$PWD" 261221_044800.wav)
cat "$work/raw/decoded.txt" "$work/drift/decoded.txt"
```

The raw run returned no decode. The corrected run returned `CQ WM6Y DM13` near 1012 Hz, with a reported −1 dB SNR and 0.0 s DT. The SNR is the decoder's estimate on transformed audio. It is not a calibrated link measurement. The [FT4 protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) describes the waveform and time conventions. Independent decoding of the same recording verifies the message interpretation and supplies no independent RF observation.
