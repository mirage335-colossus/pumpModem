# IC-7100 field checks

These checks took place on 21 December 2026 UTC at a station in Central Texas, using fixed vertical antennas and the radio's built-in USB audio. They are short, single-station observations. They do not establish general traffic rates, satellite health, a calibrated link budget, or that every signal matching a predicted trajectory came through the selected spacecraft. The passive observations below used no transmit audio or PTT. Any subsequent transmission checks are described separately.

## Positive observation

The [JO-97 pass study](jo97-live-reception.md) documents a standard FT4 CQ decoded from a real recording by Data Pump and independently by WSJT-X after a documented timing and drift search. The frequency and predicted common visibility support JO-97 as a plausible relay. A single decode does not prove the spacecraft identity. The retained short WAV and its hash permit a detector replay. The observation does not validate a new orbit or demonstrate a two-way contact.

The [LASARsat observation and native replay](lasarsat-live-reception.md) document a much stronger narrow CW signal on the 436.925 MHz downlink, including the operator identifier at one threshold and the spacecraft name. This is a useful independent receiver check. It does not establish the availability of a relay.

## Other observations

| Target | Observation and limits |
|---|---|
| LilacSat-2 | The 03:27–03:30 UTC attempt ended when the USB devices disappeared. The recording contains audio overruns and the serial controller could not verify restoration. The available portion is inconclusive. Reconnection and subsequent radio-state verification were needed before further tuning. |
| CAS-2T | A receive-only sweep of the CW downlink ran from approximately 03:36:14 to 03:50:37 UTC. The predicted pass peaked near 21° elevation. The native analysis found no FT4 or FT8 decode. In the separate spectral check, 3,135 eligible quarter-second spectra yielded at most six hits in a 16 Hz spacecraft-frame bin, while a fixed RF bin appeared 53 times. A fixed-frequency signal or local interference is a competing explanation. No recurring spacecraft beacon was established. |
| TO-108 | An initial short acquisition preceded a longer direct-USB sweep from 03:51:59 to 03:58:07 UTC, including the predicted high part of the pass. The native detector returned no FT4 or FT8 messages on either the uncorrected or predicted-slope replay. A comparison with WSJT-X on 49 FT4 and 24 FT8 slots likewise found no decode. The beacon-focused spectral check found no qualifying recurring peak in 339 eligible quarter-second spectra. A final lower-pass segment from 03:59:51 to 04:03:50 UTC also yielded no qualifying peaks in 228 eligible spectra. These checks cannot exclude an intermittent relay, traffic outside the sampled band, or a signal below the receiver's detection threshold. |
| AO-27 | A partial receive-only sweep on the descending portion of the pass, approximately 04:30:53–04:38:05 UTC, did not establish a recurring carrier. With 436.795 MHz as a reference, no 16 Hz spacecraft-frame bin exceeded one hit across 823 eligible quarter-second spectra. The narrow SSB window cannot characterize a wide FM repeater or exclude intermittent activity. The final dial and tone-squelch readbacks matched the quiet resting state. |

## Method and interpretation

The driver used the bundled orbital elements and native propagation, tuned the IC-7100 through serial control, and captured mono 48 kHz signed PCM from the radio's USB audio interface. It stepped between listening centers, applying predicted downlink Doppler at each interval's midpoint. A single radio cannot observe the whole transponder at once. The sweep and the fixed listening intervals therefore have different coverage. The later TO-108 direct-USB test checked tuning readback and used USB-D and the wide receive filter. The [radio notes](ic-7100.md) describe the routing and the distinction between receive and transmit configuration.

The spectral check considered peaks in the usable audio passband against the predicted trajectory and compared them with fixed audio and fixed RF bins. It used a 14 dB peak-to-local-median threshold and 16 Hz bins. Its hit counts are screening statistics, not independent detections or spacecraft identification. Repeated interference, changing radio gain and imperfect tuning can affect them. For TO-108 the longer sweep lost serial communication near its end, leaving radio state unknown at that instant. A later explicit readback and restoration check preceded resumption. The final segment reported successful restoration. The CAS-2T sweep also reported successful restoration.

The full recordings and device logs were temporary local evidence and are not included. Short JO-97, LASARsat and RS-44 examples are retained for replay. The negative checks can be repeated with the same method, but their original spectra cannot be independently reconstructed from this summary. Accurate absolute RF power, antenna patterns, receiver noise temperature and end-to-end clock latency were not measured. Future tests should preserve tuning and sample timestamps, separate power hits from decoded messages, and compare competing signal trajectories before associating a signal with a satellite.

## RS-44 observation and attended station test

The local prediction peaked at only 6.4° at about 04:47 UTC. The 450.7 s
preliminary recording alternated between 435.605 and 435.613 MHz satellite
frame. Neither the native detector nor ordinary WSJT-X slot searches
(60 FT4, 30 FT8) recovered a message there. At the nominal beacon,
342 usable quarter-second spectra gave at most one hit in any single
16 Hz residual bin. An [operator's report of variable translator offset](https://ericaslab.dev/post/ft4_on_sats/)
motivated a second listen around 435.6111 MHz. No strong peak appeared
in the 49 scored spectra there. These are short samples from a narrow
receiver. A quiet downlink locally does not guarantee a clear uplink elsewhere.

A single, attended FT4 CQ used an isolated development test program with
the native waveform, serial, audio and orbit libraries. This is a record of
one test. At the time of this test the Satellite tab did not assert PTT. The [subsequent opt-in function](implementation-evidence.md#field-recordings-in-the-application) has been exercised on a simulated radio transport. A previous
unkeyed silent rehearsal exercised USB playback and radio restoration.
Before the actual attempt the waveform round-tripped locally and the
controller checked the receiver state, split frequency, data mode, VOX,
USB pairing, power setting and time. A final 110 consecutive 160 ms spectra
on the selected downlink had no clipping or occupancy veto. The radio
cannot receive the return while transmitting.

| Observation | Result |
|---|---|
| Split readback | USB-D FIL1 at 435.611115 MHz and LSB-D FIL1 at 145.993662 MHz, independent transmit-frequency query matched |
| Signal plan | Nominal 145.992 MHz uplink and 435.613 MHz inverted downlink. The pre-corrected audio reference ran from 1563.05 to 1536.73 Hz. These are distinct from dial frequencies. |
| Radio levels | The 2 m VFO returned RF POWER raw 3/255 for the requested 1% setting. DATA MOD returned 03 (USB), USB MOD 44/255, RIT off. |
| Playback | Paired radio codec at 48 kHz stereo, 241,920 source frames (5.04 s), normalized peak 0.20, RMS 0.141. USB playback opened at 04:47:00.446 UTC by the host clock. |
| PTT and restoration | TX command 04:47:00.228 UTC, RX command 04:47:05.511, receive confirmed by 04:47:05.549. The separate timeout watchdog was not needed. Power, dials, modes, split and resting tone squelch were checked on release. |
| Meter samples | All 24 poll cycles returned raw PO 0, SWR 0 and ALC 34–38 during keyed playback. The earlier unkeyed silent rehearsal read zero on each meter. |

The [IC-7100 manual](https://www.icomjapan.com/support/manual/2288/)
distinguishes USB modulation level, DATA MOD source, RF power control and
the meter functions. An active ALC reading supports the presence of drive,
although the rehearsal changed both keying and audio. It cannot measure
radiated watts, establish clean modulation, or distinguish every possible
routing issue. A low-power setting and zero indicated PO do not establish
zero RF. Zero on the SWR scale cannot establish an impedance match at
this level. Independent metering or a separate received report is needed.

The [subsequent FT4 recording](rs44-live-reception.md) contains three
general calls from a different station. They are evidence of reception,
without an acknowledgement of the local CQ. No second transmission
was made to elicit a response.

The paired USB codec's later read-only check returned PCM 105/128,
−23.00 dB, enabled, on both channels. This matched `amixer` including
the seemingly high 82% slider indication. This is a subsequent observation,
not a synchronized meter trace of the transmission. If the DAC attenuation
was −23 dB then, a digital peak of 0.20 combined with it would be about
−37 dB relative to full-scale peak at unity mixer gain, before any other
gain or attenuation. The radio modulation menu is another control with no
calibrated conversion to RF watts here. This comparison gives no basis for
raising the gain to compensate. A suitable external meter into a dummy
load, with the same waveform and levels, would directly test delivered RF.

## Later beacon surveys with the revised USB-D profile

**TO-108, 05:27:45–05:38:47 UTC.** The pass peaked at 12.2°. With the
four receive DSP switches verified off, the radio alternated 30-second
dwells on 145.910 and 145.890 MHz, with three-second Doppler updates.
The [AMSAT listing](https://www.amsat.org/live-linear-satellites/) reports
carrier-only beacons at these frequencies. At 145.910 MHz the largest
16 Hz bin contained five hits in the spacecraft frame and 48 at fixed RF
near 145.908736 MHz in 930 eligible spectra. At 145.890 MHz only one
hit was found in 908 spectra. The first result strongly favors local or
terrestrial interference over a beacon following the tested track. No
relay identification or orbit adjustment follows. The radio verified
restoration on release.

**LASARsat, 05:56:23–06:06:36 UTC.** Across 1,593 eligible spectra the
most populated 16 Hz spacecraft bin had 45 hits at +288 Hz. The maxima
for fixed audio and fixed RF were 10 and two respectively. The
[second recording and replay](lasarsat-live-reception.md#held-out-pass-0602-utc)
recover `DE OK0LSR`. Reproduction with a public city coordinate required
a different residual. The dial, split and TSQL returned to baseline.

## FM surveys

### SO-50, 05:06–05:20 UTC

The USB-D recording began at 05:04:47.6 and ended at 05:20:03. The
predicted pass peaked at 61.6° at 05:13:24. The receive-only sweep used
436.795 MHz corrected at the midpoint of each three-second interval.
The radio stepped across about 19.4 kHz. After rejecting settling windows
and below-horizon intervals, 2,192 quarter-second spectra were eligible.
No 16 Hz spacecraft-frame bin exceeded one hit at the 14 dB screen.
Above-horizon quarter-second RMS ranged from −39.17 to −36.17 dBFS
with a median near −37.44. There was no compelling recurring carrier
or large power burst. The radio returned to the original VFO, FM and
tone squelch. The [repeater timer and limited filter](fm-receive-targets.md)
make this inconclusive. A vertical antenna may also have poor response
toward the zenith.

A 12 s post-pass check in native FM at a Doppler-shifted frequency near
436.78525 MHz gave nonzero AF and raw S-meter values as high as 126
without a predicted path. Do not assign isolated readings to a spacecraft.
The subsequent configuration check found NB and NR enabled in USB-D on
both bands. See [receiver processing](ic-7100.md#processing-before-the-usb-tap)
for the revised configuration. Differences between passes cannot isolate
the effect of any one setting.
