# Five stations reported AB3PI during the RS-44 pass

**22 December 2026, Cedar Park, Texas.** Local operation began about
09:41 CST. Times below are UTC. The same IC-7100, vertical antennas
and direct USB connection used for [the earlier pass](rs44-morning-pass.md)
produced four over-the-air FT4 reports on this pass. A fifth station
reported AB3PI through PSK Reporter. The strongest new evidence for
low-power operation is the last two exchanges. Both progressed from a
4 W radio setting to a report and a closing acknowledgment. The
setting is a control value. There was no inline RF wattmeter.

The [FT4 reception map](../../../_demonstration/ft4-satellite-reception/README.md) shows the receiving
sites for both morning passes and distinguishes the spot-only receiver.

## What the other stations sent

| Station and locator heard | Relevant AB3PI transmission, UTC | Radio target | Their report first copied at Cedar Park | Closing exchange |
|---|---|---:|---|---|
| KJ5PKU DM61 | 15:46:45 `KJ5PKU AB3PI EM10` | 20 W | 15:46:52.5 `AB3PI KJ5PKU -04` | RR73 sent at 15:48:00, 73 heard at 15:48:07.5 by intensive search |
| WM6Y DM13 | 15:50:15 `WM6Y AB3PI +03` | 15 W | 15:51:07.5 `AB3PI WM6Y R-01` | RR73 at 10 W at 15:51:30, 73 heard at 15:51:37.5 |
| N2YZH FN22 | 15:52:52.5 `N2YZH AB3PI EM10` | 4 W | 15:53:00 `AB3PI N2YZH -09` | R−13 at 4 W at 15:53:37.5, RR73 heard at 15:53:45 |
| KK7MNC CN87 | 15:54:07.5 `KK7MNC AB3PI -05` | 4 W | 15:54:15 `AB3PI KK7MNC R-01` | RR73 at 4 W at 15:54:37.5, 73 heard at 15:54:45 |

The [outgoing log](measurements/dec22-second-pass/transmit.csv) records
the local commands, CI-V indications, playback, raw power and ALC readings.
The [incoming log](measurements/dec22-second-pass/received.csv) records
received texts separately. These are reports of reception, with no
assumption that anyone logged a formal contact. In particular we did
not send KJ5PKU a measured reciprocal signal strength. No logbook,
spot or QSL was submitted by this experiment.

* Two [public PSK Reporter observations](measurements/dec22-second-pass/pskreporter.md)
  match KJ5PKU at 15:46:45 (−4 dB) and **KT8O** at 15:51:00
  (−13 dB during a 10 W call to N2YZH). The KT8O spot was absent
  at 15:53:19 and present at 16:00:46. The frequency fields are in
  the uplink band. Neither spot alone identifies the satellite.
* An independent [New Mexico receiver](measurements/dec22-second-pass/kd5oh/README.md)
  heard stations addressing AB3PI, including the four reports. In particular
  it heard WM6Y's R−01 at 15:50:52.5 before the local copy. A repeated
  report at two receiving sites still represents one reporting station.
  A correlation using a supplied waveform is weaker evidence than
  decoding the transmitted text from a recording without supplying it.
* The [two local RS-44 recordings](measurements/dec22-second-pass/rs44/README.md)
  establish the basis of the numerical replies. The 15:49:30 CQ from
  KK7MNC measured −5 dB. In the very next slot WM6Y measured +3 dB and
  N2YZH −13 dB in WSJT-X. Data Pump also decoded each, estimating
  +3.77 dB for WM6Y. These are measurements of earlier transmissions
  on this pass. They do not describe the instantaneous signal during
  a later reply. The R in R−01 acknowledges a report.
* The four stations on the air responded to a mixture of CQs and directed calls.
  KJ5PKU was already calling after the initial 15 W CQ. WM6Y called
  before the 10 W locator reply. N2YZH had also been called at 10 W
  on a different slot parity almost two minutes earlier. The timings
  and subsequent changes of text make successful transmission persuasive.
  An individual reported SNR need not refer uniquely to the most recent
  burst. In particular the 4 W closures are stronger evidence of delivery
  at that setting than the association of one exact SNR with one burst.

## A check on the two-leg model

The [calculation](calculations/rs44-return-reports.cpp) uses the fixed
elements for this pass and the [production relay budget](../../../include/datapump/satellite/noise.hpp).
It uses the radio setting as ground EIRP with zero net antenna gain,
nominal RS-44 response, no explicit extra load, and typical outdoor
receiver noise at zero receive gain. For each peer, the receiving
position is the center of its four-character grid at zero height.
The signs in the last column show where the same model was optimistic
or pessimistic.

| Peer | Uplink / downlink range, km | Predicted SNR, dB in 2,500 Hz | Report, dB | Report minus model, dB |
|---|---:|---:|---:|---:|
| KJ5PKU | 2,409 / 2,067 | −0.26 | −4 | −3.74 |
| WM6Y | 1,764 / 1,475 | +4.60 | −1 | −5.60 |
| KT8O | 1,740 / 2,895 | −4.79 | −13 | −8.21 |
| N2YZH | 1,893 / 3,359 | −12.35 | −9 | +3.35 |
| KK7MNC | 2,135 / 1,828 | −4.75 | −1 | +3.75 |

The [calculated comparison](measurements/dec22-second-pass/report-comparison.csv)
also samples 9 × 9 positions across each grid. The largest difference
from the center is about 0.6 dB. This only tests the geographical
assumption. The reporting receivers' antennas, gain, noise, elevation
patterns, actual positions and software are unknown. Only successful
receptions enter this table. The residuals cannot define percentiles,
minimum required watts, or a general offset to apply to other satellites.

For the two 4 W rows the nominal spacecraft inputs are about −108.25
and −109.39 dBm. Assumed small-signal gain near 123 dB gives approximately
29.75 and 22.89 mW of carrier demand, respectively. The model computes
spacecraft input noise separately and combines reciprocal signal-to-noise
ratios for the two legs. The resulting uplink C/N₀ is about 61 and
60 dB Hz. The corresponding downlink C/N₀ is only 22 and 29 dB Hz.
Those calculated levels depend on all the assumptions above. None
of the observed reports measures the amplifier gain or its output.

The controller's nominal demand percentage uses free-space loss and
3 dB of additional loss. The signal model adds a low-elevation term.
For the 20 W call at 21.58° the first calculation gives 1.84% of
5 W, or 91.82 mW before rounding the percentage. The second adds
0.47 dB loss and gives 82.35 mW. These are different estimates of
demand before shared limiting. The reports provide no reason to
force delivery of 20% of shared output on a working link.

For [one-way Matrix planning](one-way-link-margin.md), retain an
independent receiver budget, including any building loss, and check
the full message window. These tests demonstrated FT4 from the Cedar
Park vertical-antenna station. The other stations' installations are
unknown. The experiment did not test a Matrix payload, indoor reception,
a calibrated sensitivity threshold or an ionospheric propagation index.
All replies and power changes required individual operator actions.
No received message automatically triggered either.

## How this pass was run

The direct USB setup used the radio's CI-V A port and paired USB Audio
CODEC. The native experiment used the working tree based on
`2c4bcb4bc4443ec6344daf01c98b4276b6ed62c0`, including local changes,
with the [Legacy controller](../../../src/gui/legacy/controller.cpp),
[satellite panel](../../../src/gui/legacy/satellite_panel.cpp),
[radio monitor](../../../src/satellite/monitor.cpp) and FT4/FT8 intensive
CPU search. The operator entered a separate request for every send.
The only experimental change to the RS-44 radio plan was a downward
ceiling on requested watts, rounded to supported radio steps. The
explicit 4 W menu choice was below the 10 W experimental ceiling. The
two values are separate columns. No changes were made to the FT4
encoder, Matrix payload format or application networking.

The station used USB-D on receive and LSB-D on the inverting uplink.
The transmit audio multiplier was unity, USB MOD 44/255 and leased
stereo playback 116/128. The host reported synchronized time, with
offsets around +50 ms before the run and +41 ms during the pass.
No time step was necessary. Nominal FT4 slots start every 7.5 s.
The timestamps labeled `seen` in the outgoing table are host polling
times, unsuitable for measuring RF onset or latency. Four rows lack
an explicit receive-stop status sample. Real reception followed all four.
A queued and cancelled request on JO-97 has its own row with no PTT.

At 15:40 UTC the external [element check](compiled-catalog.md#offline-element-snapshot)
found all 20 AMSAT element lines identical to the ten pairs already
compiled into the application. CelesTrak and AMSAT source hashes
matched those of the earlier check. No rebuild for new elements was
needed. The application used only local elements, devices and files.
Both instrumented paths enabled the offline guard before starting
workers. The native offline test passed socket blocking, local IPC,
thread and exec checks, including inherited IP descriptors for both
families. A separate receiver client and public spot queries ran
outside Data Pump. The current account already had serial ACLs. The
host's no-new-privileges flag prevented the device-specific
[persistent setup](../../../tools/ic7100_usb_access.py) via `sudo -n`.

### Receiver windows

* **JO-97.** The [local recording](measurements/dec22-second-pass/jo97/README.md)
  contains an FT4 acknowledgment near 5° elevation. The baseline USB
  dial was 145.855800 MHz. Nine distinct FT4 messages were copied by
  slot and text. Three 3.85 W transmissions and one 35 W transmission
  produced no confirmed report for AB3PI. That is an unknown uplink
  outcome even though the Po reading rose from 34–35 to 147.
* **RS-44.** The [revised pairing](rs44-morning-pass.md#operating-adjustment-in-legacy)
  put the tracked dials at 435.610300 and 145.992100 MHz before
  Doppler. The two cursor positions were 790 and 1,960 Hz. The local
  inverting sum included the −2,600 Hz correction. The 13 plays used
  targets of 20 W (three), 15 W (two), 10 W (three) and 4 W (five).
  The 68 receive rows represent 66 distinct slot and text pairs. Two
  texts were found by both ordinary and corrected passes in the same
  slot. Twenty-two distinct receptions were addressed to AB3PI.
  The restricted transcript represents plus signs with underscores.
  The tables preserve the displayed text. No FT8 was identified.
* **Morse reference.** With a tracked 435.601000 MHz USB dial, the
  [three RS44 identifiers](measurements/dec22-second-pass/beacons/README.md)
  began about 27 s apart. Their first and last tones near 1,353
  and 1,348 Hz give a residual of about −2.65 kHz from the 435.605 MHz
  listing. The prior correction found the signal again, with a difference
  of tens of hertz. Only the third clip yielded the exact ID in the
  stock tuned Legacy decoder. A fixed dot-duration analysis recovered
  all three. The offsets combine receiver, payload and orbit errors.
  The previous offset helps acquisition. These observations alone cannot
  identify a change in the orbit.
* **TO-108.** [AMSAT](https://www.amsat.org/live-linear-satellites/)
  describes approximately two seconds on and five seconds off. A
  continuous [5.04 s FT4 frame](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.html)
  would span an interruption under that
  pattern. We surveyed the two published carriers, including a return
  to 145.910 MHz near peak elevation. The [beacon measurements](measurements/dec22-second-pass/beacons/README.md#to-108-carrier-checks-on-the-same-morning)
  include controls for the expected period. From 15:59:55 to 16:01:45
  we also tracked the FT window at 145.917000 MHz USB before Doppler,
  including culmination at 15.6°. The two transient power events were
  about 206 Hz apart in the corrected frame. No FT4 or FT8 decoded.
  We did not transmit to TO-108. One narrow receive window at a time
  cannot establish that the entire payload was inactive. On the second
  beacon visit, 46 of 75 one-second peaks fell within 20 Hz of a fixed
  ground RF frequency near 145.908700 MHz. Counting power alone would
  have been misleading.

### Recovering the final beacon word

The original tuned Legacy result above and the following automatic
[satellite CW replay](../../../tests/test_satellite_cw.cpp) exercise
different paths. A fresh satellite detector used to wait for another
mark before publishing the last word. None of the three individual
12 s clips produced a complete identifier that way. Using the decoder's
measured word gap during key-up now yields exactly one `RS44` from each
clip, with no added silence. The result repeats at a 150 Hz translated
audio reference. Both runs use a tuning cue from the previous pass.
They do not supply the expected text to the detector.

The test also feeds independent power peaks through the time-varying
receive geometry. After each clip the fitted bias is within 6 Hz of
−2,650 Hz under the reconstructed dial assumption. The text supplies
no frequency or orbit update. The result supports reacquisition with
a prior tuning estimate and does not separate orbital, spacecraft and
station frequency errors.

### Applying the recordings to Matrix Listen only

The [incoming log](measurements/dec22-second-pass/received.csv) gives
approximate satellite-frame first tones. For each distinct pair of slot
and text, subtract the Doppler-free USB dial from `approx_down_tone0_hz`.
The [listening window](../../../src/gui/satellite_traffic.cpp) is centered
1,550 Hz above that dial. These comparisons assume perfect tracking.

| Relay | Previous USB dial | Revised USB dial | Earlier placement | Revised placement |
|---|---:|---:|---:|---:|
| RS-44 | 435.610500 MHz | 435.610490 MHz | 64/66 | 66/66 |
| JO-97 | 145.855750 MHz | 145.855688 MHz | 7/9 | 9/9 |

* RS-44 uses the [earlier 400–2,515 Hz first-tone criterion](contact-planning.md#correct-the-receive-frequency-before-increasing-power).
  The first tones from 435,610,894 through 435,613,000 Hz land at 404–2,510 Hz.
  This includes the earlier nominal channel and all 22 later messages
  addressed to AB3PI, up from 20. On the earlier pass 32 of 33 still fit.
* JO-97 cannot fit all these observations and the [earlier high caller](jo97-live-reception.md)
  inside that narrower interval. Count all four tone centers inside the
  simulated 300–2,700 Hz filter. The lowest first tone at 145,856,008 Hz
  maps to 320 Hz. The highest earlier example at 145,858,300 Hz places
  its fourth tone at 2,674.5 Hz, allowing just 25.5 Hz on the high side.
  The separate synthetic caller at 145,858,350 Hz can now extend beyond
  the nominal filter. Its RF frequency stays fixed.

The JO-97 dial moves by approximately three FT4 tone spacings
(62.5 Hz rounded at the new dial), preserving the earlier frequency
grid to within 0.5 Hz. The [five-minute Cedar Park simulation](../../../tests/test_satellite_simulation.cpp)
starting at Unix second 1797828720 illustrates why even small changes
matter. At 145.855685 MHz it recovered five FT4 messages from three
grids. At 145.855688 MHz and the previous 145.855750 MHz it recovered
six from four grids. All three placements had 15 complete in-band FT4
frames. The extra grid came from a caller near 2 kHz in audio, well
inside the modeled filter. The test does not isolate the effects of
frequency-bin alignment and the particular simulated noise realization.

These are placement counts from already decoded traffic. A real filter
rolls off, and dial hold, oscillator offsets and prediction errors can
consume the remaining clearance. The change leaves the Legacy split,
Matrix message channel and orbital corrections alone.

The [satellite detector regression](../../../tests/test_satellite_detector.cpp)
replays the three later 12 kHz recordings at their slot epochs with
four seconds of trailing silence. All five RS-44 texts decoded initially.
The JO-97 acknowledgment failed from a fresh detector with the file
starting exactly at the slot boundary. Adding 100 ms of leading silence
recovered it. A separate three-sample shift at 12 kHz was already enough
for intensive search. This dependence on sample alignment helps explain
why the [continuous monitor and Legacy replay](measurements/dec22-second-pass/jo97/README.md)
could succeed on the same event.

The [historical search](../../../src/gui/satellite_detector.cpp) now
starts its sampling grid 31 samples earlier at 8 kHz, accounting for the
startup delay of the analytic filter. Only this grid gets a silent prefix.
The decoder rejects starts in the prefix and subtracts it before measuring
the observed time, frequency or drift. The original live search remains
unchanged. The fresh detector then recovered all six texts without
prepending audio to any WAV. This tests the existing recordings and
does not establish how often another search phase helps in general.

### Terrestrial FT8 and release

The [receive-only HF comparison](measurements/dec22-second-pass/hf/README.md)
found strong evidence of long-distance reception on 20 m. In three
slots, the native intensive search found 73 FT8 events, all corroborated
by WSJT-X, which found another 57. Neither implementation decoded
anything in the three selected 10 m slots. The difference is useful
for receiver development. It is not a satellite link measurement.

All radio sessions ended. At 16:05:54 UTC an independent Hamlib read
returned 440.000000 MHz, FM, PTT off, TSQL enabled. Both PCM channels
were back at 105/128, unmuted. A subsequent Hamlib read at 16:08:38
confirmed the 254.1 Hz squelch tone, unchanged dial and mode, and PTT
off. The batch command uses `get_ctcss_sql` without a leading backslash.

The [table reconstruction](calculations/dec22-second-pass.cpp) fixes
the element pairs, station heights and slot midpoint convention.
The observation columns are transcribed from the capture and controller
logs. Run the commands at the top of the source with a separate output
directory to regenerate the geometric and RF columns. Compare the
resulting files with the two retained CSVs. The two-leg comparison
can be regenerated by running [its separate program](calculations/rs44-return-reports.cpp)
and comparing stdout with the retained comparison CSV.
