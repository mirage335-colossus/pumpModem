# Legacy field trials with one IC-7100

**Cedar Park, Texas · 21 December 2026 CST · 22 December 2026 UTC**

The tracked receiver decoded **82 FT4 messages** during a predicted RS-44
pass. A separate replay found additional messages. No FT8 message,
addressed reply to AB3PI or independent report of AB3PI was confirmed.
The strongest evidence about this station's transmitter came **after**
the pass. In a terrestrial comparison at fixed RF setting, raising the
paired USB playback level changed the radio's raw peak forward-power
indication from 0 to 50 on a scale of 255. The test did not measure watts.

Times below are UTC on 22 December. Subtract six hours for local time on
21 December. This field log extends the [earlier RS-44 observation](rs44-live-reception.md)
and [receive-only Legacy rehearsals](legacy-satellite-presets.md#direct-usb-checks-in-cedar-park).

## Station and time reference

The station had one IC-7100, separate vertical antennas for 10 m, 2 m
and 70 cm and no external amplifier. The geometry used a prior Cedar Park
fix, approximately 30.5033° N, 97.8011° W and 280 m assumed height. The
operator could be at a nearby site. Actual antenna patterns, feed losses,
local noise, obstructions, transmit power and height were unmeasured.

An attended native diagnostic used the production [Legacy session](../../../src/legacy/session.cpp),
[radio plan](../../../src/gui/legacy/satellite_panel.cpp), [satellite monitor](../../../src/satellite/monitor.cpp)
and [CI-V driver](../../../src/satellite/rig.cpp) with direct USB control,
the matching USB Audio CODEC and the Linux offline guard. It requested
at least 48 kHz hardware audio and recorded the logical 8 kHz samples.
This tested the operating signal chain and a diagnostic command loop.
It did not exercise every GUI action. The same transceiver could not
monitor the downlink while transmitting. There were also gaps during
restoration, restarts and preflight.

The host already reported synchronized time. Two host checks reported
offsets of +49.873 and +16.788 ms, jitter of 31.495 and 28.930 ms, and
root distances of 26.068 and 20.927 ms. No clock step was requested.
The diagnostic checked kernel synchronization and estimated error below
100 ms, and compared wall and monotonic time during operation. Neither
the host status nor a completed playback measures actual RF onset against
an independent UTC reference. External reception-report checks were made
separately from Data Pump. The application had no need for network access.

## Choosing a receive window

The predicted RS-44 pass ran from roughly 01:16:31 to 01:34:24 above
the trial's low-elevation cutoff, peaking near 01:25:08 at 30.96° with
a closest slant range near 2,135 km. The [compiled elements](../../../src/satellite/elements.cpp)
were about 29 hours old. For reproducibility the pair used here was

```text
1 44909U 19096E   26354.85551647  .00000034  00000-0  82694-4 0  9992
2 44909  82.5202 215.6597 0218417  68.0069 294.4082 12.79750881326226
```

[AMSAT's RS-44 frequency plan](https://www.amsat.org/two-way-satellites/rs-44/)
and the [Legacy dial derivation](legacy-satellite-presets.md#translating-a-search-window-to-a-moving-radio-dial)
give the inversion and sign convention. The experiment applied −1,700 Hz to
the nominal 435,612,000 Hz USB search dial, giving 435,610,300 Hz before
Doppler correction. A 1,900 Hz first tone corresponded to 435,612,200 Hz
in the satellite frame and 145,992,800 Hz on the reciprocal uplink.
The uplink LSB dial adds the audio frequency after correcting the RF
tone for uplink Doppler. The receiver used USB-D and FIL1, the transmitter
LSB-D. The loop requested updated plans about every 0.3 s. Actual radio
changes depended on command latency, state and readback.

Of the [82 field detections](measurements/rs44-20261222/ft4.csv), 79 had
first-tone audio frequencies below 1,700 Hz in the tracked window.
The median was 763 Hz. With the nominal USB dial, a tone at that median
would fall about 937 Hz below the dial in the ideal correction model.
The lower search window is therefore a useful initial choice on RS-44.
It can miss higher stations. The sample is conditional on what the
selected filter and receiver could see, with no simultaneous comparison
at the other dial. The −1,700 Hz is a window adjustment, separate from
an oscillator or orbit correction. No FT8 activity was established at
either dial. The [JO-97 examples](legacy-satellite-presets.md#translating-a-search-window-to-a-moving-radio-dial)
also show why one universal offset would be a poor default.

## Tracked reception and raw replay

The first 111.9665 s of captured audio produced no live FT decodes.
The 48 kHz conversion often delivered 160 samples followed almost
immediately by eight more. A busy monitor lock could discard a block and
break an entire decoder window. A bounded retry of up to 200 µs now
covers short collisions. A memory-only regression exercises those
paired callbacks. This finding explains a way to lose reception. It
does not establish what was on the air throughout that first interval.

The following five runs covered 806.8965 s of actual receiver audio.
The live [satellite detector](../../../src/gui/satellite_detector.cpp)
used a continuous virtual dial to account for discrete retunes and
predicted downlink motion. The replay ran the native Legacy FT browsers
on the original audio as it arrived from the already Doppler-tuned radio.
Here **raw** means no further virtual-dial correction. It does not mean
a fixed physical dial. The history column counts additional replay
decodes absent from the ordinary replay.

| Run | Audio (s) | Tracked live | Raw replay | History added | Tracked and raw replay |
|---|---:|---:|---:|---:|---:|
| B | 285.1110 | 31 | 28 | 0 | 26 |
| C | 169.8110 | 17 | 17 | 0 | 16 |
| D | 106.5535 | 17 | 16 | 1 | 16 |
| E | 124.6980 | 11 | 13 | 0 | 11 |
| F | 120.7230 | 6 | 5 | 0 | 5 |
| **Total** | **806.8965** | **82** | **79** | **1** | **74** |

Matching the same mode and exact text with burst midpoints less than
one second apart gave **88 distinct FT4 events** across the three
outputs. Five were unique to the ordinary replay, eight to tracked
reception and one to history. Different window origins, bank resets
and tuning make this a comparison of whole searches. It cannot measure
a Doppler-only gain, guarantee that the integrated GUI will show 88,
or establish that deep search keeps up in real time. The comparison
motivates keeping both audio paths and merging duplicate reports.

The live events ran from 01:18:47.966 to 01:33:55.491. There were
46 CQs and eight distinct apparent sender calls. Repetitions,
replies and multiple decodes from a slot are correlated. These are not
82 independent users or contacts. Geometry and traffic support the
RS-44 association, but FT text does not authenticate the sender or
identify the spacecraft. The result does not estimate traffic on
other passes, other relays or frequencies outside the filter.

* Predicted elevations at decode time ranged from 4.33° to 30.89° and
  ranges from 2,141 to 3,989 km. Each CSV row uses the nearest recorded
  plan within 0.3 s of the estimated burst midpoint. The associated dial
  and audio frequency are detector coordinates. The log lacks every
  physical command's precise acknowledgment time.
* Only 24 events supplied a usable [2,500 Hz reference level](ft4-received-levels.md).
  Their median was −9.55 dB, with observed values from −14.49 to −5.00 dB.
  The neighboring-noise bounds are diagnostics. They do not include
  all calibration errors. Blank fields mean no estimate. Decodable
  signals with fits are a selected subset. These numbers cannot fix an
  uplink EIRP, receiver noise temperature or transponder gain in isolation.
* Of 47 residual slope fits, 39 lay within ±0.5 Hz/s of zero. The range
  was −0.91 to +13.05 Hz/s. The outliers matter. A remote operator's
  tuning, uplink motion and translator drift can all enter the result.
  Repeated observations of one caller cannot substitute for the
  [independent-pass checks](passive-tuning.md). No new orbital solution
  or independently validated timing correction follows from this pass.

## Reproducing the short comparison

The retained [audio](measurements/rs44-20261222/d3.f32) is a contiguous
35.9685 s segment from run D, starting at original sample offset 564,680.
It contains 287,748 little-endian float32 mono samples at 8 kHz with an
estimated start of 01:28:44.38410. Its SHA-256 is
`ddc58d3138bf6153e56fcf7f8449ce40e699417c29aa4732bf5161b6c7317de2`.
This segment preserves both a history-only message and a tracked-only
message, which the summary alone cannot reproduce.

The [sample table](measurements/rs44-20261222/d3.samples) records Unix
block-end time, rebased sample offset, block length and rate. Zero counts
mark discontinuities. Interior entries group roughly a second of
callbacks. The [event extract](measurements/rs44-20261222/d3.events)
preserves requested plans (`T`) and tracked FT events (`D`). For `T`,
the columns after the time are elevation and azimuth in degrees,
range in km, range rate in km/s, downlink slope in Hz/s, planned RX
and TX dials in Hz, tuned flag and send-loop flag. For `D`, they are
associated dial, mode code (1 for FT4), audio frequency, detector score
and text, optionally followed by fitted level and bounds or residual
slope and uncertainty. A send-loop flag can include unkeyed preflight.

The [comparison program](calculations/rs44-tracked-replay.cpp) reads
the saved field detections and reruns both Legacy searches. It cannot
rebuild the live detector's exact dial trajectory. The full table above
records the original comparison. Only the short excerpt is included
for waveform replay. With a Ninja build in `build/dev` and the native
`test_legacy_ftx` target already built, run from the repository root

```sh
cd build/dev
ref=../../_ref/satellite/Astra-6.3
tmp=$(mktemp -d)
libs=$(ninja -t commands test_legacy_ftx | tail -1 | sed -E 's/^.* -o test_legacy_ftx +//;s/ +&&.*$//')
c++ -std=c++20 -O2 -I../../include "$ref/calculations/rs44-tracked-replay.cpp" -o "$tmp/replay" $libs
base="$ref/measurements/rs44-20261222/d3"
"$tmp/replay" "$base.f32" "$base.samples" "$base.events"
rm "$tmp/replay"
rmdir "$tmp"
```

The replay produced six saved field events, five ordinary replay events,
one history addition, five matches and no FT8. It found `N4ZWQ WD0GOL R-10`
only in history. The live detector alone found `N4ZWQ WD0GOL 73`.

## Attended uplink attempts

Each send required an explicit command. The diagnostic checked the
waveform by local loopback, the clock, receive activity, available
spectrum, the paired device and CI-V readback. The [FT4 and FT8 protocol
paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) describes the two
waveforms. Legacy targeted the FT4 leading ramp at 452 ms into a
7.5 s slot and FT8 at 500 ms into a 15 s slot. Completed FT4 playbacks
generated 40,320 logical samples each and FT8 generated 101,120,
respectively 5.04 and 12.64 s at 8 kHz. The following are intended
slot starts, not measured RF timestamps.

| Slot UTC | Mode and text | Nominal RF setting | RF register /255 | PCM peak fraction | Raw Po / ALC |
|---|---|---:|---:|---:|---:|
| 01:20:00 | FT4 `CQ AB3PI EM10` | 0.5 W | 3 | 0.20 | 0 / 14 |
| 01:24:22.5 | FT4 `CQ AB3PI EM10` | 1 W | 5 | 0.37 | 0 / 13 |
| 01:25:07.5 | FT4 `CQ AB3PI EM10` | 1 W | 5 | 0.37 | 0 / 13 |
| 01:26:00 | FT8 `CQ AB3PI EM10` | 1 W | 5 | 0.37 | 0 / 13 |
| 01:30:00 | FT4 `N2YZH AB3PI EM10` | 4 W | 20 | 0.40 | 0 / 12 |
| 01:30:45 | FT4 `N2YZH AB3PI EM10` | 4 W | 20 | 0.40 | 0 / 12 |
| 01:31:22.5 | FT4 `NF3R AB3PI EM10` | 4 W | 20 | 0.40 | 0 / 13 |
| 01:33:07.5 | FT4 `NF3R AB3PI EM10` | 8 W | 41 | 0.40 | 0 / 12 |

The eight attempts completed keying, playback and return to receive.
Two earlier replies intended for 01:28:00 and 01:28:45 failed preflight,
generated no samples and did not key. The diagnostic had raced successive
RF readbacks with a tuning update. It was changed to wait briefly for
one valid snapshot. The production serial owner separately verifies
settings before keying.

The pass used left-channel playback, a paired PCM mixer reading of −23 dB
and USB MOD 44/255. All eight Po peaks read zero. A completed software
send cannot establish the emitted level. No addressed reply was decoded.
Separate [PSK Reporter retrievals](https://beta.pskreporter.info/pskdev)
at 01:25:29, 01:38:31 and 01:57:44, each for sender AB3PI over the
previous hour, returned no reception-report rows. A further two-hour
query at 02:14:21 UTC also returned zero reports. Lists of active
receivers in those responses are not spots. Reporting coverage, tuning,
latency and mode selection all limit this negative result.

The single radio prioritized the active RS-44 window. The overlapping
[FO-29 operator notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/)
limits that relay to SSB and CW. No digital test targeted it.
Predicted sunlight on [AO-7](https://www.amsat.org/two-way-satellites/ao-7/)
did not establish which relay was working or give a verified FT window.
The pass is not a test of either satellite's availability.

## The terrestrial drive check

After the pass, a separate attended test used 144.170 MHz USB-D and
the same radio in both directions. A persistent signal near 2,000 Hz
audio led to use of a clear interval near 1,350 Hz instead. The first
tone was nominally 144.171350 MHz. Each test used the same identified
FT4 CQ on both playback channels in phase, nominal 8 W (RF register
41/255) and USB MOD 44/255.

| Slot UTC | PCM peak fraction | Paired PCM gain | Peak Po /255 | Peak ALC /255 |
|---|---:|---:|---:|---:|
| 01:38:15 | 0.40 | −23 dB (105/128) | 0 | 13 |
| 01:39:15 | 0.78 | −23 dB (105/128) | 0 | 13 |
| 01:44:15 | 0.78 | −12 dB (116/128) | 50 | 13 |

The last two trials kept the generated peak fixed. The 11 dB mixer
change accompanied the first nonzero forward indication. Both channels
were restored to −23 dB after return to receive. The result supports
checking the **whole playback path** when the radio keys with little
indicated output. It does not establish that changing channel count
helped, that every zero reading meant no radiation, or that a higher RF
setpoint alone would have solved the problem. There was no calibrated
wattmeter, independent receiver recording of our transmission, spectral
purity test or measurement of internal noise.

The [IC-7100 manual](https://www.icomjapan.com/support/manual/2288/)
and [paired mixer implementation](../../../src/gui/matrix/ic7100_mixer.hpp)
distinguish the data modulation source, its level, the host playback
controls and RF power. Use normal, clean audio drive and the radio's
RF control for the requested power. PCM peak fraction is relative
to digital full scale. It cannot define a universal analog line level.
The measured −12 dB point is a bounded recovery choice on this codec
and weak-drive profile. It is neither a reason to lower a higher existing
level nor evidence that 0 dB would be linear. Do not use a zero meter
reading as an instruction to keep raising power. These terrestrial
results leave the earlier satellite uplink unconfirmed.

The [WSJT-X 2.7 transceiver setup guidance, p. 25](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.pdf#page=25)
also judges drive by listening to a clean transmitted tone and observing
how RF output responds to a small decrease in audio. This supports
checking for overdrive as well as underdrive. This trial established
an indicated response, without locating the onset of compression.
At fixed downstream gain a weaker wanted signal loses margin against
noise introduced after the attenuation. These readings do not measure
that noise, and the noise at the antenna could also change with the
radio's RF control.

The subsequent receive-only control check followed 144.170 and
144.174 MHz USB-D, parked at 440 MHz FM TSQL and reacquired 144.174 MHz
USB-D on Console. In a separate check without a playback stream or PTT,
the production mixer code verified both channels moving from 105 to
116 and back to 105. These checks exercised the software changes
independently of the earlier on-air experiment.

## Independent beacon check

A subsequent receive-only LASARsat pass, roughly 01:45:50–01:50:59,
peaked near 7° elevation. The receiver used the [earlier +290 Hz
correction](passive-tuning.md) on the 436.925 MHz beacon with a
700 Hz target tone. The bundled NORAD 62391 element epoch was
`26354.52184953`. Two recognizable CW fragments were

| UTC | Audio | Native output |
|---|---:|---|
| 01:46:42.233 | 649.78 Hz | `DE OK 0 L S R 73 FROM` |
| 01:50:31.405 | 644.68 Hz | `DE OK0LSR` |

Other text was garbled. The two residuals, about −50 and −55 Hz relative
to the target, support keeping some search width even after a successful
earlier pass. The [mission and CW evidence](lasarsat-live-reception.md)
supports the association. Receiver error, beacon frequency, trajectory
and timing still enter together. This result neither calibrates the
IC-7100 oscillator separately nor proves an improved orbit.
