# RS-44 Matrix launch checks from Cedar Park

**23 December 2026, 16:12–16:15 UTC.** The Cedar Park operator saw
**CI-V acknowledged** and a planned **50 W** setting on the USB-connected
IC-7100. The operator reported no TX light for the first opening. The
software also reported “radio or audio preparation exceeded the launch
window” during the attempts. None of the three plans below has a
confirmed transmission. A CI-V acknowledgment concerns tuning. The
displayed watts and estimated relay demand describe the planned link.

| Opening in Cedar Park (CST) | Train | Rate | Copies | Looks |
|---|---:|---:|---:|---:|
| 10:12:54 | 49.2 s | 15.625 Bd | 3 | 4 |
| 10:13:47 | 49.2 s | 31.25 Bd | 6 | 2 |
| 10:14:18 | 32.8 s | 31.25 Bd | 4 | 2 |

All three used 62.5 Hz spacing, one cell per tone, the 145.981 MHz
nominal uplink and the 435.624 MHz nominal downlink. The first plan
had to finish by 10:13:58. Subtracting the entire train left about
15 seconds to start, through approximately 10:13:09.

## Independent receive check

A separate client began recording [KD5OH in Alamogordo](http://www.kd5oh.net:8073/)
at 16:09:35 UTC. The receiver reported one listener when the client
selected its 434–436 MHz RTL-SDR profile and allowed audio recording.
Data Pump remained offline. The site coordinates used for the downlink
were 32.74884° N, 105.97760° W, 1,234 m. The USB passband ran from
+100 to +4,600 Hz at 12 kHz sample rate. The dial in Hz followed
`435624000 − 2600 + predicted downlink Doppler − 2310`.

The replay removed the commanded dial changes and predicted Doppler,
then supplied complex 8 kHz samples to the native Matrix receiver. It
used the Public Amateur setting, assumed FEC channel 0, each reported
waveform and six overlapping search windows across about ±291 Hz.
No message was confirmed in these opening windows. The unknown radio
launch state alone precludes estimating path loss or a power shortfall
from this result. A power comparison would need verified RF output
and a coincident return. The [earlier Highland FT4 test](rs44-highland-reception.md)
used another receiver and pass.

### Later manual PTT on the Console

The operator reported seeing substantial output on microphone PTT
around 16:19–16:20 UTC. The screenshot shows Matrix Console receiving,
**FORCE: Legacy Modem**, the RS-44 Matrix channel, Public Amateur,
FEC channel 0 and text `AB3PI`. It does not establish the key-down
interval, USB audio content or actual uplink dial during transmission.
The nominal 450 MHz Console shift in the link command defines the
waveform configuration. Legacy controlled the physical split.

The native Console planner reproduced 15.625 Bd, 62.5 Hz spacing,
ten copies, 1,850 Hz audio and a ±450.28 Hz search. All seven words
need 143.36 s of DATA followed by 20.48 s of quiet. In the inverting
relay, a 1,850 Hz tone on a split set for 1,500 Hz would return 350 Hz
above the intended center. We tried both continuous uplink tracking
(16:14–16:23 UTC) and a held uplink dial (16:16:30–16:22:50 UTC,
anchored at 16:19:30, +350 Hz and the predicted change in Cedar Park
uplink Doppler). A further seven-minute replay from 16:16 centered
350 Hz higher and enabled overlapping receive windows and carrier
tracking. None of the three replays yielded a DATA word.

The unmodified 178 s control interval from 16:09:36 returned no DATA.
In a separate copy of the reconstructed IQ, the native public transmitter
added the seven words at +200 Hz starting at 16:09:39.584. With signal
power 9.36 dB below total recorded background power in each word, the
native receiver recovered all seven words, the text and completion from
quiet. This checks the decoder and configuration after conversion. It
does not test the antennas, radio audio routing, relay or SDR demodulator.
The ratio is relative to the recorded bandwidth and gain, not a calibrated
link measurement or a sensitivity threshold.

The receiver closed at 16:25:28 UTC, after predicted loss of sight at
both ends. The [archived KD5OH recording](measurements/rs44-matrix-20261223/README.md)
keeps the original ADPCM, packet times, requested dials and predicted
downlink for the control, scheduled openings and manual attempt. The
listening replay starts at about 16:09:36 UTC and has no injected
signal. Conversion assumes 230 ms audio latency and 120 ms command
latency. Packet arrival times alone cannot verify either latency or
continuous reception at the antenna. Retire temporary replay products
when the operator's timing and transmission review is complete.

## Why an acknowledged radio can miss an opening

[Earlier Cedar Park measurements](legacy-satellite-presets.md#direct-usb-checks-in-cedar-park)
gave 200 and 201 ms for small changes to both dials. The
[Matrix tracking loop](../../../src/gui/matrix/satellite_panel.cpp)
normally updates every 200 ms. In revision `9dc7fb65`, preparation
required an idle serial worker and an exact match between the current
request and the acknowledged dials. A newer request can arrive before
the scheduler observes both conditions. The same check runs again after
half-duplex capture stops.

The [moving-radio fixture](../../../tests/test_satellite_live.cpp)
delays each dial write by 110 ms while the pass clock advances. Against
the original implementation it reached the 12-second test timeout
still receiving, with CI-V acknowledged. This reproduces a stall before
the actual 15-second launch deadline. The original station display did
not identify which preparation step blocked the live attempts.

With the change, the same advancing-clock test played one nonzero
message and returned to reception. The fake radio recorded TX frequency
and power queries between the last dial write and first PTT request.
These checks establish the software behavior on a delayed transport.
There was no further live RS-44 launch test during this pass.

The [radio monitor](../../../src/satellite/monitor.cpp) now allows
preparation during dial motion when the previous split was acknowledged
within one second, each dial differs by at most 100 Hz, and mode,
sideband, power, TX power group and other controls still agree. These
are preparation bounds only. The final check serializes tuning and
verifies the latest split, power and USB modulation before keying.
The [launch procedure](../../../docs/matrix-satellite.md#schedule-a-live-message-for-a-future-pass)
retains device binding, deadlines, cancellation and operator supervision.

The [next JO-97 pass](jo97-matrix-launch.md) used a different FSK rate,
a different uplink band and a different satellite. Keep its results
separate from the RS-44 manual and scheduled attempts.
