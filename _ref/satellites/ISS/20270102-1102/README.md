# ISS ARISS UHF Satellite Tunnel, 2 January 2027

**The operator saw RF power. No recorded source establishes that the ISS
repeated the message.** Neither the station GUI nor the web audio yielded a
verified Tunnel message. [The ordinary desktop receiver](desktop/README.md)
did decode a separate control page in recorded background. The station's capture mode, the limited web
coverage and the last keying check all matter to that conclusion.

[Active station](station/status.png) · [Final station display](station/result.png) ·
[Receiver experiment](REPLAY.md) · [Measurements and checksums](SHA256SUMS)

**Scope.** This record covers the ARISS UHF 50× stripe attempt only.
The [previous evening's SONATE-2 page](../../SONATE-2/20270101-2343/README.md)
used DP0SNX at 145.825 MHz, a scheduled Rapid field detector and local
Wide IF during the send. The station verified that page live and again
in [desktop replay](../../SONATE-2/20270101-2343/README.md#ordinary-desktop-confirmation-on-2-january).
The ISS cancellation and the negative-offset miss below give no evidence
of a failure in that SONATE-2 path.

## Station and schedule

The operator had already started and armed the normal IC-7100 GUI when
observation began. The [running binary](station/binary.sha256) matched
`build/dev/datapump-gui`. No additional hardware session, test keying,
re-arming or clock change was performed. Analysis used the native build in
the checkout at `93a7c7d6`. The source revision alone does not identify
the earlier running binary.

* [Map](station/armed.png) and [status](station/status.png) show Cedar Park
  with a 5 mile area. Geometry used 30.503322 N, 97.801092 W, height assumed
  0 m. This is the GUI reference position, without a separate GPS fix.
* The scheduled interval was **11:02:21–11:09:16 UTC** (05:02:21–05:09:16
  CST). The ISS peaked at 11:05:49 UTC, 18.6°. The selected service was
  ISS ARISS 437.825 MHz simplex. The [ARISS frequency list](https://www.ariss.org/contact-the-iss.html)
  distinguishes it from the voice repeater on 437.800. The [status page](https://www.ariss.org/current-status-of-iss-stations.html)
  listed UHF APRS with testing in progress. A service listing cannot
  establish digipeater acceptance during any particular exchange.
* AB3PI, draft `ab3pi`, channel 0, AMATEUR zeros, Auto rate, 50× selected,
  Auto power, 100% volume, 145 dB downlink loss, 0 dB indoor loss and
  **3 dB configured planning margin**. The preview showed minima of
  **−2.2 dB uplink and +4.5 dB downlink**. These are model outputs.
  There is no calibrated power, deviation, received level or live spare
  SNR measurement.
* At 11:04:26 the application showed **18/62**, FM-D transmit,
  437.820072 MHz up and 437.829928 MHz down, consistent with approaching
  Doppler. The GUI held the radio and USB audio endpoints. The sampled
  [ALSA capture state](station/active-alsa.txt) was running mono 48 kHz
  S16_LE. No other process was attached to the radio or its audio to
  record this pass.
* The operator saw RF output, was unsure of returns and did not
  intentionally stop transmission. The map occupied most later observations.
  At 11:09:24 the GUI showed **Satellite transmission cancelled before PTT**
  and no received message. The draft remained available. No later
  transmission was armed by the investigation.

### Interpreting the cancellation

[The session loop](../../../../src/gui/tunnel/session.cpp) displays
`sent+1` before trying the key. Reaching 18 establishes progress past
17 earlier ISS iterations. The photo cannot establish how many of 62
ultimately radiated. [The rig](../../../../src/satellite/rig.cpp) emits
this exact message on a failed authorization callback immediately before
the CI-V PTT command. [Radio control](../../../../src/gui/tunnel/radio.cpp)
checks the stop token and the session's authorization. The ISS branch
rechecks the clock, exchange fit and coverage after radio preparation.
The end of the pass is a plausible place to fail this check. The first
observation of the error is not a timestamp for that particular check.
No per-key log resolves its cause or identifies the last successful key.
The cancellation applies to that attempt and is compatible with earlier RF.

**Decode echoes** was checked. In this version the live sending path sets
`echo_if` for a scheduled SONATE-2 field train. The ISS 50× sending branch
instead uses Doppler-tracked USB-D for replies and FM-D for TX. Passive
Wide IF and the SONATE-2 recording/replay path are different choices. No
local raw ISS IF capture or per-exchange return log was found. This pass
cannot qualify the IC-7100 as a Wide IF echo receiver.

## Time and orbit checks

[Before](station/timecheck.txt) and [after](station/post-timecheck.txt)
the bulk of the observed transmission, independent NTP replies put
Cloudflare and Google ahead of the system by 31.5 and 27.7 ms, then 27.1
and 24.5 ms. NIST timed out. The [system service](station/sync.txt) and
[post-pass state](station/post-sync.txt) had an active peer. Network
asymmetry and jitter limit absolute accuracy. No material clock step was
observed. These are host measurements, not OpenWebRX sample timestamps.

The [installed OMM](orbit/2027-01-02-04_38-OMM.kvn) for NORAD 25544 had
epoch 1 January 19:04:00.901632 UTC. [CelesTrak](orbit/ISS-CelesTrak.kvn)
returned the same orbit to feed precision at 11:04:58, epoch
19:04:00.900768. [AMSAT](orbit/ISS-AMSAT.kvn), extracted from its feed at
11:05:07, was older. See the [CelesTrak](orbit/celestrak.headers) and
[AMSAT](orbit/amsat.headers) response headers. The existing prediction
was kept in place. The [native 5° predictions](orbit/tables.log) agree
on 11:02:13–11:09:23 and peak time at home. The window used for sending
is shorter. Use the [one-second geometry](orbit/iss-11-00-to-11-15-rates.csv)
for numerical comparisons since some display columns in the pass table
round to integers. The 437825 column uses the installed orbit and nominal
RF multiplied by one minus radial speed in km/s divided by 299792.458.
There was no validated station-specific orbit fit.

## Original web audio

All times below are **UTC arrival times**. Each file has a same-name
`.tsv` containing Unix ms, end-of-payload byte cursor and commanded USB
dial in Hz. Arkansas adds server center and RF sample rate. All five
payloads are original OpenWebRX ADPCM for 48 kHz mono audio, totaling
**15,818,190 bytes**. Each final cursor matches its file. Arrival jitter
does not measure missing RF samples. The receivers permitted recording.

| Site and file | First to last arrival | Bytes | Interpretation |
|---|---|---:|---|
| [NG5P initial](web/east/AR-ISS437825.initial-badcuts.adpcm) | 11:05:43.432–11:05:49.770 | 155,690 | Wrong initial cuts. Nominal carrier above the +12 kHz edge. |
| [NG5P short](web/east/AR-ISS437825-USB-partial-1.adpcm) | 11:06:33.352–11:06:39.086 | 140,570 | Corrected cuts. Separate fragment. |
| [NG5P main](web/east/AR-ISS437825-USB2.adpcm) | 11:07:06.118–11:12:18.618 | 7,561,402 | Late coverage and background. |
| [K7OLI](web/west/OR-live-ISS-1.adpcm) | 11:06:35.752–11:09:16.038 | 3,879,718 | ISS below horizon throughout. |
| [Westgate](web/west/OR2-live-ISS-1.adpcm) | 11:06:27.253–11:09:16.150 | 4,080,810 | ISS below horizon throughout. |

[NG5P](https://owrxp.ng5p.com/) in Arkansas used 34.81 N, 92.21 W,
166 m and a fixed 437.813 MHz dial. Its 56.54° peak occurred at 11:06:05.
Web recording began too late for the opening. The first request used
−12 to +12 kHz. Corrected requests used +90 to +23000 Hz. The short
receiver process stopped, leaving about 27 s to the next file. The
main file covers only the last **130 s** of the scheduled uplink, plus
later audio. At the tail the server changed sample rate and moved out
of band. Analysis stops before that transition. See the filtered
[initial](web/east/run.log) and [corrected](web/east/usb.log) logs.

[Oregon 1](web/west/OR-live-ISS-1.monitor) and
[Oregon 2](web/west/OR2-live-ISS-1.monitor) used 437.811 MHz USB with
+90 to +23000 Hz cuts. Both had negative geometric elevations by the
time they began recording. They provide background controls only.
The idle receiver profiles were selected as sole clients and restoration
was requested. Completion of restoration was not confirmed. The
[North Texas receiver](web/ntx/wait.monitor) was serving other listeners
at 131 MHz. It was left alone.

## Independent evidence

**Offline transmit check.** Using the same [native uplink modulator](../../../../src/tunnel/transmit.cpp)
called from the GUI, a fresh public control record with the same displayed
message generated 62 normal 50× uplink frames. Independent Dire Wolf
decoding with bit repair disabled recovered [62 of 62](rf-check/uplink-summary.txt).
Each recovered frame matched the expected 23-byte AX.25 header and
[all 256 payload bytes](rf-check/uplink.tsv). This checks the source
waveform before routing, PTT, USB drive, RF modulation and relay reception.
It does not reconstruct the station's actual random record.

The public [ISS packet feed](https://spaceaprs.com/api/packets?platform=iss&limit=100)
showed an [RS0ISS beacon](reports/after.json) at 11:02:32.740 via KM7DOS-10.
The [AB3PI query](reports/after-ab3pi.json) was empty. Both responses at
11:10 and the [11:22:50 recheck](reports/recheck-utc.txt) were byte-identical.
Neither Internet gateway coverage nor delivery is guaranteed. A second
lookup at FindU could not verify the servers’ TLS certificate chains.
No result from those servers is counted.

The [SatNOGS Network query](https://network.satnogs.org/api/observations/?format=json&norad_cat_id=25544&start=2027-01-02T10%3A45%3A00&end=2027-01-02T11%3A26%3A00)
at 11:49:58 UTC returned [ten observations](reports/satnogs.tsv) for
NORAD 25544. None targeted 437.825 MHz. The closest overlapping
[observation, 15794252](https://network.satnogs.org/observations/15794252/),
ran 11:03:15–11:10:02 on 437.800 MHz in FM. Its
[waterfall](https://s3.eu-central-1.wasabisys.com/satnogs-network/data_obs/2027/1/2/11/15794252/waterfall_15794252_2027-01-02T11-03-15.png)
ends near +24 kHz, short of the nominal +25 kHz packet carrier.
The station metadata reports IQ dump disabled. The published material
cannot supply full-band IF for the missing period. This check establishes
the limits of the archive as queried, without ruling out other stations.

An independent AX.25 check used the [earlier narrow FM projection](../../SONATE-2/20270101-1105/receiver/frontend.hpp)
on Doppler-recentered IF, with gain 0.2 before scaling by 26000 to PCM16.
A unity-gain attempt clipped and was rejected. Debian Dire Wolf
`1.7+dfsg-2+deb13u1`, `atest -F 0 -B 1200 -P E+ -D 4`, recovered
[one synthetic check frame](rf-check/atest-synth-project.log) after 12 kHz
AFSK generation, 48 kHz FM remodulation at 2.4 kHz deviation and the same
projection. There were zero decoded packets from [main through 11:09:16](rf-check/atest-ar-scaled.log),
[short](rf-check/atest-ar-partial-scaled.log), [Oregon 1](rf-check/atest-or-scaled.log)
or [Oregon 2](rf-check/atest-or2-scaled.log). Terminal color codes are
removed in these logs. This separate check cannot exclude a carrier or
traffic below its threshold. The GUI's Tunnel receiver needs no packet
decode to recover a page.

Keep the original audio and maps as field measurements for the unresolved
relay question, asymmetric offset response and false-stripe controls.
The [native study](REPLAY.md) regenerates derived PCM. Disposable WAV,
duplicate PCM, build output and private desktop profiles are excluded.
