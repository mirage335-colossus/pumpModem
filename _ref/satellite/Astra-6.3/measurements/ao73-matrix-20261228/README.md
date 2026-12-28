# AO-73 Matrix FSK field test · 28 December 2026 UTC

**Cedar Park, Texas → AO-73 → W2NDG, Highland, New York.** Two independent
openings yielded the transmitted word **1004**. The second recording produced
**`ab3pi`** with the ordinary native receiver after offline frequency and time
alignment. The first recording stopped one quiet slot short. Neither a live
GUI decode nor an acknowledgement from a receiving operator was observed.

[Listen to the second return](captures/AO-73-NY-101009-UTC.wav) ·
[Complete receiver trace](analysis/actual-NY.decode) ·
[Replay procedure and controls](replay.md) · [Checksums](SHA256SUMS)

![Received spectrograms with the two FSK bursts and their separate Morse identifiers](AO-73-reception.png)

## What a receiver implementation needs to handle

| DATA start UTC | Cedar Park / NY elevation | Public opening | NY FSK residual | NY Morse residual | Native result |
|---|---:|---:|---:|---:|---|
| 10:08:15.360 | 10.7° / 27.1° | 585433755 | +1,931 Hz | +1,941 Hz | [DATA 9.86048, four quiet slots](analysis/loud.decode) |
| 10:10:09.024 | 19.1° / 12.8° | 585433792 | +2,447 Hz | +2,459 Hz | [DATA 11.88515, five quiet slots, complete](analysis/actual-NY.decode) |

Each residual is relative to the nominal **145.958 MHz** downlink after
applying the NY orbital Doppler prediction. Positive means higher RF. FSK
values are the winning bins of a 15.625 Hz grid. The CW values come from an
independent spectral measurement during the ID, a few seconds later.
The DATA cutoff was 9.10737. Scores are detector statistics, not dB.

* **Reacquire during a pass.** The NY FSK peak moved about 516 Hz in
  113.664 seconds, an average of about +4.5 Hz/s between observations.
  This exceeds the ±435.41 Hz fine-search radius of this profile.
  Reusing the earlier +1,930 Hz correction [missed](analysis/matched-stale.decode)
  on the same second audio that succeeded with +2,447 Hz. The two
  observations do not establish a constant slope, a jump, or a universal
  offset. Use a coarse search to find a new center and keep a narrow search
  around it. Retune only when the needed spectrum falls outside the captured
  passband. A tone crossing multiple bins can carry wanted data.
* **Search timing independently.** Even at +2,447 Hz, omitting the +80 ms
  adjustment of the NY recording epoch [missed](analysis/matched-time.decode).
  A [coarser +2,400 Hz center](analysis/timed2-0.decode) with that adjustment
  still yielded the complete text. Network buffering and station UTC are
  separate uncertainties. Never write this adjustment to the system clock.
* **Keep receiver-specific evidence separate.** On the second burst KD5OH
  in New Mexico ranked 1004 first at about +2,831 Hz. Its Morse energy
  peaked near +2,838 Hz, about 380 Hz above NY. Its
  [native receiver](analysis/actual-NM.decode) did not accept DATA.
  Fort Worth [also missed](analysis/actual-FW.decode). The West Virginia
  recording covered a different part of the band and did not rank 1004
  first. No second site confirmed a complete message. Residuals combine
  station, SDR, propagation, orbit and transponder errors. Do not enlarge
  every receiver's declared oscillator tolerance or fit orbital time from
  these offsets alone.
* **Distinguish the uplink receiver from the beacon.** A local feature near
  the telemetry frequency drifted differently from the returned signal.
  A beacon correction alone would have missed the Matrix return. The
  [FUNcube team](https://funcube.org.uk/overview/) describes a cold-positive
  uplink displacement of up to 15 kHz and [AMSAT-UK](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/)
  identifies receiver temperature drift. The unchanged uplink worked in
  eclipse here. This one pass cannot identify the band edges or establish a
  sunlight rule. A wider downlink search cannot compensate for an uplink
  outside the actual passband.
* **Keep the observed quiet requirement.** The first NY session stalled at
  10:08:31 UTC. Do not pad that stream or concatenate the reconnect to claim
  completion. Preserve the deep fades visible in both recordings when
  comparing interleaving and detection. Two one-word transmissions leave
  longer messages, indoor coverage and the minimum power untested.

## Station and waveform

The operator supervised an IC-7100 with separate vertical antennas, trees in
the path and no external amplifier. The operator estimated at most −1.5 dBi
net gain toward the pass. The full 35 W UHF setting would imply at most about
24.8 W EIRP under those assumptions. No calibrated meter measured radiated
power. The station clock reported synchronization before the pass, with a
reported offset magnitude of about 31 ms. UTC here is the station time base.
Local time was CST, six hours earlier. The station released the radio at
10:15:45 UTC and all remote sessions closed.

A temporary driver used the native Data Pump radio, mixer, Matrix waveform
and scheduling components. The repository HEAD during the test was
`33cf7bfed94db4b0400517c87b9deae8bc9b8246`. The local development build
was in use. This identifies the source baseline, not a certified clean build.

* **435.142 MHz** nominal uplink, inverting transponder, split LSB-D TX and
  USB-D RX. Both trials used identical nominal RF, full RF setting without
  courtesy reduction, Public Amateur, FEC channel 0, lowercase text
  `ab3pi`, one 10-bit word. The receiver profile allowed depth five.
  Only one word was present. Each opening used its own public schedule,
  32 positions, 62.5 Hz spacing, 31.25 Bd, three copies, 96 keyed 32 ms
  intervals and 3.072 s DATA. Native adaptive transitions and keyed phase
  were retained. No message header was added.
* The driver rendered at 48 ksample/s, gain 1, PCM scale 32,500 and audio
  reference 1,531.25 Hz. Tone centers ran from 531.25 to 2,468.75 Hz.
  With `q = 1 − range_rate_km_s / 299792.458`, the requested TX dial was
  `round(435142000 / q + 1531.25)` Hz, refreshed about every 0.2 s.
  The preflight RX dial was `round((145958000 + correction) × q − 1650)`,
  using +8,000 then +2,000 Hz. This change affected the listening check only.
  DATA was followed by 200 ms silence and the Morse ID AB3PI.
* [First log](station/test.log) and [second log](station/verify.log)
  include checks, CI-V PTT, USB MOD 44/255, PCM 120/128 (−8 dB), playback,
  TX dial samples, radio restoration and raw meters. The four DATA Po
  readings were 203/195/196/212 and 183/201/189/184 respectively.
  Peak 216 included the ID. Zero can also represent an unavailable read.
  Sparse samples cannot establish a continuous RF envelope or explain fading.
  No outgoing RF recording was made.

## Original recordings

[Station audio](station/) is signed 16-bit little-endian mono at 48 ksample/s.
The three IF recordings total 510 s. Their companion `.dials` files contain
Unix seconds, commanded RF dial Hz and elevation degrees, ending with release
status. The first command precedes audio startup. The dial log is not a
sample-accurate RF timestamp.

| Recording | Seconds | Purpose |
|---|---:|---|
| pretest.pcm | 7 | Before rise, USB-D dial 145.933350 MHz |
| early.pcm | 144 | 10:05:15 UTC, USB IF tracking 145.959 MHz |
| test-before.pcm | 5 | USB-D preflight before the first opening |
| beacon.pcm | 47 | 10:08:30 UTC, USB IF tracking 145.935 MHz |
| verify-before.pcm | 5 | USB-D preflight before the second opening |
| late.pcm | 319 | 10:10:25 UTC, USB IF tracking 145.956 MHz |

The IC-7100 could not listen during its own transmission. The following
independent OpenWebRX streams supply the return observations. The servers
advertised recording support. These are demodulated USB audio requested
at 90–5,500 Hz, 12 ksample/s mono. They contain neither raw RF IQ nor
calibrated field strength. Keep the full streams for testing acquisition
before the known opening, noise, dropouts, and false detections away from it.

| Stream(s) | Receiver and coordinates used for prediction (latitude, longitude, m) | Requested center offset(s) |
|---|---|---:|
| NYssb-01, NYssb-02 | W2NDG, Highland NY, w2ndg.mynetgear.com, 41.74309, −74.02873, 200 | +2,400 Hz both |
| FW-01, FWret-01 | Ham Encounters, Fort Worth TX, sdr2.hamencounters.com, 32.821796, −97.319701, 13 | +7,400 / +2,600 Hz |
| NM-01, NMret-01 | KD5OH, Alamogordo NM, www.kd5oh.net, 32.74884, −105.9776, 1,234 | +9,500 / +2,050 Hz |
| WV-01 | Wellsburg WV, laurelnhardy.ddns.net, 40.27759436, −80.54065, 400 | +4,900 Hz |

The first NY profile yielded no audio. The 2 m SSB/CW profile worked and
reconnected for the second recording. The `ret` streams searched nearer the
first measured return. A second WV request stopped to avoid switching
another listener's band. The [stream inventory](captures/streams.tsv)
includes the SDR front-end rates and centers, distinct from the recorded
audio rate. The last TSV packet byte count equals each original file size.
The WAV is a ten-second listening excerpt from NYssb-02, starting about one
second before the second burst. Use the original streams for analysis.

## Prediction and evidence boundaries

[Orbit inputs](orbits/) include the original paired KVN and TLE files from
the [AMSAT GP update](https://orbdata.amsat.org/gpdata/AMSAT-GeneralPerturbations.kvn)
obtained at 10:01 UTC. Use the archived KVN for this test. NORAD 39444
had epoch 2026-12-27 09:41:23.536 UTC. CP used the approximate Cedar Park
position 30.5052, −97.8203, 240 m. The one-second tracks cover eclipse
entry and exit. Columns are Unix UTC seconds, predicted 145.958 MHz RF
at the receiver in Hz, elevation degrees, predicted ground RF to reach
435.142 MHz in Hz, and illuminated fraction. The CP peak was about 20.75°
at 10:11:05 UTC. Both openings were in predicted eclipse.

Retain these measurements with their source, including negative results.
They preserve a moving carrier, a timing-sensitive successful decode, a
truncated stream, weak off-site evidence and a separate IF beacon candidate
that a clean waveform or table of peak scores cannot reproduce.
