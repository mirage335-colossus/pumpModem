# Two FT4 return reports through RS-44, 22 December 2026

**Cedar Park, Texas, 07:51–08:06 CST. All times below are UTC.** A
supervised IC-7100 using the station's vertical antennas and no external
amplifier received signal reports addressed to AB3PI from NF3R and N2YZH.
Both exchanges reached RR73. A separate receiver in Highland, New York,
decoded AB3PI's FT4 reply. **No FT8 transmission was independently
confirmed.** This updates the earlier [unanswered calls](rs44-auto-field.md).
It establishes a usable uplink at particular settings on this pass.
It does not establish an omnidirectional link margin for other passes.

See [how these observations changed the software](contact-planning.md)
for the Matrix and Legacy receive paths, the two-window beacon test
and the interpretation of the remote level.

The [FT4 reception map](../../../_demonstration/ft4-satellite-reception/README.md) shows both reporting
stations and the independent Highland receiver alongside the later pass.

## Evidence for both directions

| UTC slot | What the receiver decoded | Evidence |
|---|---|---|
| 13:59:07.5 | `AB3PI NF3R +22` and `AB3PI N2YZH +07` together | [Cedar Park audio](measurements/rs44-20261222-am/261222_135907.wav) also contains a WV8T CQ. Both reports reached Cedar Park at −11 dB by WSJT-X. |
| 13:59:52.5 | `AB3PI N2YZH +07` | [Highland](measurements/rs44-20261222-am/highland/261222_135952.wav), repeated report |
| 14:00:00 | `N2YZH AB3PI R-11` | [Highland](measurements/rs44-20261222-am/highland/261222_140000.wav), −14 dB at that receiver |
| 14:00:07.5 | `AB3PI N2YZH RR73` | [Highland](measurements/rs44-20261222-am/highland/261222_140007.wav). The corresponding local recording lost its last 0.255 s of waveform and did not decode this acknowledgment. |
| 14:00:37.5 | `AB3PI NF3R RR73` | [Cedar Park](measurements/rs44-20261222-am/261222_140037.wav), following `NF3R AB3PI R-11` at 14:00:30 |

The signed numbers in the two reports describe how the **other stations**
reported hearing AB3PI. The R−11 text acknowledged a report and returned
the locally measured value. No calibrated field strength, transponder
loading or exact RF power can be recovered from the reports. RR73 is a
closing acknowledgment here, even though it looks like a grid locator.
No public log entry, QSL or report was submitted by this experiment.

[Independent receiver checks](rs44-remote-check.md) give the station
geometry, oscillator comparison, raw receiver settings, external decoder
commands and a negative FT8 control. Two decoders recovered the indicated
messages. They analyzed the same recordings. The second physical station
provides independent evidence that local playback actually crossed the
relay. The public receiver changed bands before the next local reply.
The Cedar Park radio could not monitor its own transmission.

## What was sent

A temporary native harness used the Legacy panel, session, modem, USB
audio, CI-V monitor, UTC slot guards and Linux offline guard at
`9997703e` with the [refreshed catalog](compiled-catalog.md). It limited
Auto to 20 or 30 W for this experiment and could change the offset between
transmission and reception. These were attended trials. There was no relay
selection by inference from untrusted received text, autonomous QSO
mechanism, or addition of an FT transmitter to Matrix.

The [transmission record](measurements/rs44-20261222-am/transmit.csv)
contains 10 FT4 and 5 FT8 frames. The earlier command intended for 14:04
expired before it could key and is excluded. The FT8 calls were
`CQ AB3PI EM10` at 13:52:45, 13:53:30, 14:01:15, 14:03:00 and 14:05:00.
All five used 20 W settings. The first two used the earlier automatic
pairing. The third used the successful FT4 uplink and the last two used a
first tone 770 Hz lower to move the inverted output higher in the window.
The last frame began near 5° elevation with the operator's horizon setting
at zero. No other relay offered a comparable simultaneous digital window
at this site. No terrestrial or other satellite transmission was part of
this pass test.

The synchronized host showed about +1.1 ms offset in preflight. No clock
step was needed. Nominal first samples were at +452 ms on the 7.5 s FT4
grid and +500 ms on the 15 s FT8 grid. Radio control verified PTT. Each
completed send played 40,320 or 101,120 logical samples at 8 kHz through
the paired sound card at a hardware rate of at least 48 kHz. USB-D received
the downlink and LSB-D drove the inverting uplink. USB MOD read 44/255,
digital audio gain was unity, and the playback lease used 116/128 on both
channels. Raw Po peaks were 69–120 and ALC 8–10 on 0–255 scales. These
numbers confirm a local response. PTT, the host slot and drained audio
alone cannot measure the start time or quality of the radiated waveform.
A separate generated 1,690 Hz FT8 frame with the same CQ decoded at
1,690 Hz and displayed DT 0.0 in WSJT-X. That is a format check only.

The control layer reported restoration after each session. Both PCM
channels returned to 105/128, unmuted. Serial access already worked for
this user. The station environment set `NoNewPrivs`, preventing a separate
`sudo -n` attempt to install the [device-specific udev rule](../../../tools/ic7100_usb_access.py).
No persistent permission change was confirmed. External orbit downloads,
public spot checks and public receiver captures were separate from the
application, which used local devices and files.

## Why the earlier receive offset could hide an uplink

The [AMSAT passband](https://www.amsat.org/two-way-satellites/rs-44/)
has a nominal inverting sum of 581.605 MHz. The earlier blank offset put
the receive dial at 435.610300 MHz and the reciprocal transmit dial at
145.994700 MHz. This was a good way to find callers. It assumed the
published sum was exact. The independent recording gives a way to test
that assumption.

* At 14:00:00 the commanded uplink first tone in the satellite frame was
  145.993000 MHz minus 1,690 Hz, or 145.991310 MHz. Its nominal return
  was 435.613690 MHz. Highland measured roughly 435.610626 MHz.
* Two simultaneous common callers in the next slot place Cedar Park
  about 421–422 Hz higher than Highland. On the Cedar Park frequency
  scale the expected return is therefore about **435.611048 MHz**.
  Subtracting the nominal return gives **−2,642 Hz**. That comparison
  assumes short-term stability across adjacent slots and the commanded
  uplink frequency. The local station was transmitting, so this is an
  inferred local frequency.
* At 14:02:02 a 14.95 s beacon recording with a tracked reference of
  435.601950 MHz had a keyed line near 447 Hz. At 14:05:38 another
  34.97 s on 435.601000 MHz put it near 1,393 Hz. Both imply
  435.60239–435.60240 MHz, about **−2.6 kHz** relative to the catalog
  beacon. A 60 ms coherent envelope with 10 ms hops gave a partial
  `44` and then `S44`, with dots near 0.18 s and dashes near 0.54 s.
  A complete automatic Morse identifier was not recovered. An earlier
  [SkyRoof operating example](https://ve3nea.github.io/SkyRoof/users_guide/skyroof_users_guide.pdf#page=79)
  used approximately −1.9 kHz and recommends checking uplink alignment
  separately. The two independent comparisons here agree only to tens of
  hertz and cannot isolate individual oscillators or determine the orbit.

With the older pair, a 1,520 Hz first tone would have appeared around
−1,080 Hz on this receiver if the −2.6 kHz error persisted. That is below
the USB audio window. Moving only the receive window and blindly mirroring
the change on transmit can therefore work against the operator. The
change of split, which callers were listening, slot parity, range,
polarization and loading all varied. These observations cannot identify
a unique reason for the earlier missed calls.

### Operating adjustment in Legacy

With **Offset (Hz)** blank, [Legacy Satellite](../../../src/gui/legacy/satellite_panel.cpp)
now starts RS-44 FT4 and FT8 at 435.610300 MHz USB-D and **145.992100 MHz
LSB-D**. This subtracts a rounded 2,600 Hz from the old sum. A 790 Hz
cursor recreates the successful 145.991310 MHz uplink and aims to return
near the same cursor. At 1,500 Hz the intended first tone is 145.990600 MHz.
For audio frequency a and q = 1 − range rate / c, the received USB dial is
(435610300 + a) × q − a. The transmitted LSB dial is
(145992100 − a) / q + a. This applies each Doppler factor to RF, once.

A blank RS-44 beacon offset starts 2,600 Hz below the published beacon
with the usual 700 Hz listening tone. Entering **0** restores nominal
pairing. An explicit **−1700** recovers the earlier mirrored FT dials.
Any explicit number overrides the automatic correction. This is a starting
estimate for Legacy, with tests on approaching and receding passes.
The on-air test switched dials manually and used 1,690 Hz transmit audio.
The new cursor alignment was derived afterward and tested offline. It
has not been verified over the air as an automatic setting. Neither the
orbital elements nor other radios' or satellites' passband models inherit
this station-specific adjustment. The single-station offset may change.

## What this constrains in a link simulation

The [reconstruction](calculations/rs44-morning.cpp) freezes the element
pair and logged frames. It evaluates the [two-leg model](../../../include/datapump/satellite/noise.hpp)
at each waveform midpoint. TX trim in the CSV is the **downlink offset
used while sending in the earlier software**. The intended uplink tone
was 145993000 − trim − audio, in Hz. The predicted dial is a continuous
calculation, not a log of every CI-V write. Distances are slant ranges.
Free-space columns use the intended uplink and approximately 435.611 MHz
downlink. The modeled link uses the catalog center frequencies, ground
settings as EIRP at 0 dBi, typical noise, the nominal gain and default
spacecraft state. No pass-specific fading or measured competing load was
fitted. Highland columns are hypothetical outside its actual recording.

| AB3PI slot | Setting | Cedar Park elevation and range | Uplink free-space loss | Model carrier demand |
|---|---:|---|---:|---:|
| 13:58:30 to NF3R | 30 W | 28.0°, 2,080 km | 142.10 dB | 184 mW |
| 13:59:00 to N2YZH | 30 W | 27.1°, 2,113 km | 142.23 dB | 177 mW |
| 14:00:00 returning R−11 | 20 W | 24.3°, 2,230 km | 142.70 dB | 102 mW |
| 14:00:30 returning R−11 | 20 W | 22.5°, 2,313 km | 143.02 dB | 91 mW |

For the independently recorded 14:00:00 frame, the model gives uplink
C/N₀ of 66.5 dB Hz. The Highland downlink was about 1,457 km at 51.5°
elevation, with 148.50 dB free-space loss. The two-leg model predicts
+3.7 dB in 2,500 Hz, while the Highland decoder read −14 dB. That
**17.7 dB shortfall** includes the assumed transmit efficiency, spacecraft
gain, instantaneous fading, loading, receiving antenna, receiver noise,
filter edge, quantization and decoder estimator. None was independently
calibrated. The +22 and +07 reports were from other receivers and concern
earlier frames. They cannot replace the Highland measurement in that
comparison. The observed spread argues for retaining both strong and weak
scenarios, without using a single report to increase the power target or
assign an orbital correction. The reported 20 W setting worked at least
once. Lower power at the same placement was not tested.

Recreate the CSV from a configured native build. Numbers depend on the
current profile and model, while the TLE and field log are fixed.

```sh
study=_ref/satellite/Astra-6.3
work=$(mktemp -d)
c++ -std=c++20 -O2 -Iinclude "$study/calculations/rs44-morning.cpp" \
  build/dev/libdatapump_satellite.a -o "$work/budget"
"$work/budget" > "$work/transmit.csv"
diff -u "$study/measurements/rs44-20261222-am/transmit.csv" "$work/transmit.csv"
```

## Receiver comparison

The [Cedar Park event table](measurements/rs44-20261222-am/cedar-ft4.csv)
compares 15 contiguous FT listening intervals, 2,208,356 logical mono
samples at 8 kHz (276.0445 s). The final column,
`new_intensive_corrected_hz`, records the rebuilt receiver. The other
native columns are the pre-change baseline. Native runs appended four
seconds of zero padding to flush each interval separately. Blank frequency
cells mean no matched decode. The comparison required identical text
and a start within 400 ms of the expected first sample. Two messages in the short
14:00:07.5 capture had incomplete tails. Across the intervals there were
32 complete FT4 waveform opportunities and nine complete FT8 opportunities.
Several signals can share one slot. The 14:01:29 recording had a segment
break. Its four apparent FT4 messages are excluded from these counts.

* Raw CAT audio already included physical Doppler retunes. The second
  path corrected the residual steps using dial history. It used original
  samples in 8,224 positions without a usable correction reference. Both
  refined searches recovered the same 30 FT4 events. Before the retry,
  intensive processing also recovered these same 30, with no net extra
  event. WSJT-X recovered **33 FT4 events** and no FT8. The set consists
  of 19 distinct texts and includes repeated calls.
* An approximate fixed-dial control reapplied the changing predicted
  downlink frequency to analytic corrected audio. For each recording,
  integrate D(t) − D(midpoint), with D = −435611800 × range rate / c
  from the refreshed orbit at the Cedar Park site, 270 m height and
  0.1 s interpolation. Refined replay retained **4 of 30**. This is a
  digital counterfactual on already filtered audio. It cannot recreate
  the analog passband, tuning effects or the AGC of an untuned receiver.
* In the [last four-signal slot](measurements/rs44-20261222-am/261222_140522.wav)
  the ordinary decoder found N2YZH at −6 dB. WSJT-X also found WB0WQS at
  −15, WV8T at −17 and W9NWR at −16 dB. Their synchronization peaks were
  already among the leading six proposals. Increasing the candidate count
  would miss the reason for these failures. A wider trial varying time,
  fine frequency and amplitude versus energy did not find the three.

### A bounded intensive FT4 retry

The [native refinement](../../../src/legacy/ftx.cpp) now gives failed
stationary FT4 finalists one extra attempt when intensive search is on.
Adjacent FT4 tones differ by whole cycles per symbol. Retain the complex
matched outputs with continuous fitted carrier phase. For each proposed
middle tone, maximize the magnitude of the sum over the 16 possible
neighbor-tone pairs, then use the existing normalized soft decisions,
LDPC checks and CRC. This is a local approximation to the multi-symbol
detection discussed in the [FT4/FT8 protocol paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).
It assumes a sufficiently stable phase for three symbols (144 ms).
It neither requires a known message nor relaxes integrity checks.
There is no new FT8 retry, GPU mode, Matrix waveform, or transmission
format. More attempts can still increase the chance of a false decode.

Replaying the same corrected recordings with the rebuilt library recovered
**33 of 33** external message/slot matches, with no extras, including
all four in the last slot. The last slot motivated the change and is
therefore a regression case. It cannot estimate general sensitivity.
The separate [synthetic regression](../../../tests/test_legacy_ftx.cpp)
uses five simultaneous off-grid signals with deterministic noise.
A local CPU comparison on a Ryzen 5 PRO 5650U using 74.858 s of input
plus four 4 s flushes took 6.33–6.38 user seconds with the retry versus
6.17 and 8.93 without. The slower baseline overlapped other tests.
These small, contended runs do not establish a throughput ceiling or a
general speedup. Noise and silence controls returned no messages.

### Replaying the retained evidence

The six WAVs are 7.5 s excerpts, 12 kHz mono signed 16-bit PCM. The
Cedar Park files were aligned to the UTC slot and converted from the
corrected 8 kHz stream with a 48-tap Hann-windowed sinc. Their integer
filenames omit the half-second. The [Highland study](rs44-remote-check.md)
explains the separate timing estimate there. Each file was also replayed
alone with a fresh WSJT-X 2.7.0 working directory. The three local files
yielded 3, 3 and 4 messages respectively, and the Highland files 3, 1 and
3. These small fixtures retain the actual evidence of both exchanges and
the weak multi-signal failure.

The [full local audio](measurements/rs44-20261222-am/cedar-8k.tar.xz)
and [capture index](measurements/rs44-20261222-am/captures.csv) retain
the weaker and empty windows needed to repeat the 276.0445 s comparison.
The archive SHA-256 is
`337f8b251cb5f06d1559bdb12485ac8b07f5b94de9c869ab59000f2906663911`.
Each filename starts with the integer part of the estimated Unix time of
the first sample. Use the index for fractional seconds. Both extensions
contain headerless mono 8 kHz IEEE float32 little-endian samples.
`.raw` includes the physical CAT retunes. In `.f32` the monitor has also
corrected the residual frequency steps, with original samples retained
where no correction was available (`uncorrected_samples`). No additional
Doppler correction is needed. The files preserve the input and output of
that operation without an exact timestamped CI-V command trace. The two
beacon windows have only a `.raw` copy because the streams were identical.
Exclude them and the discontinuous window from the FT comparison. Each
FT window starts a fresh decoder and ends with a four-second zero flush.

The [native slot replay](calculations/rs44-ft4-wav.cpp) uses the
application's WAV reader, rational resampler and FT browser. On the
Linux Ninja development build, after `./build.sh test legacy`, use the
same library list as the Legacy integration test. It recovered all 17
messages on the six isolated files. The last local file adds three
intensive results. All other messages in the excerpts were ordinary
decodes. This checks the converted audio separately from the original
8 kHz stream.

```sh
(
  cd build/dev || exit 1
  study=../../_ref/satellite/Astra-6.3
  clips="$study/measurements/rs44-20261222-am"
  work=$(mktemp -d)
  libs=$(ninja -t commands test_gui_legacy | tail -1 | sed -E 's/^.* -o test_gui_legacy +//;s/ +&&.*$//')
  c++ -std=c++20 -O2 -I../../include "$study/calculations/rs44-ft4-wav.cpp" -o "$work/clips" $libs || exit 1
  "$work/clips" "$clips"/*.wav "$clips"/highland/*.wav
  mkdir "$work/audio"
  tar -xJf "$clips/cedar-8k.tar.xz" -C "$work/audio"
  awk -F, -v path="$work/audio/" '$6=="FT"{print path int($1)".f32"}' "$clips/captures.csv" |
    xargs "$work/clips" --f32
)
```

To repeat the independent WSJT-X check from the repository root, use a
fresh directory per recording to isolate any decoder history.

```sh
base=$PWD/_ref/satellite/Astra-6.3/measurements/rs44-20261222-am
for source in "$base"/*.wav "$base"/highland/*.wav
do
    work=$(mktemp -d)
    cp "$source" "$work/"
    (cd "$work" && OMP_NUM_THREADS=1 jt9 -5 -p 7 -w 0 -m 1 -d 3 -a . -t . -L 250 -H 3000 *.wav)
done
```

## Public reports and limits

An external [PSK Reporter](https://pskreporter.info/) listener ran from
13:49:21 to 14:10:23 UTC. It matched AB3PI as sender on any band plus
2 m and 70 cm FT4/FT8. Fourteen distinct candidate satellite-frequency
reports covered seven other senders and three reporters. Four were on
435–438 MHz and ten used 145.800–146.020 MHz labels, which can represent
the uplink or a logging frequency. All were FT4. Report delays were
16–135 seconds. No AB3PI spot arrived. The separate
[one-hour sender query](https://retrieve.pskreporter.info/query?senderCallsign=AB3PI&flowStartSeconds=-3600&rronly=1&noactive=1&nolocator=1&rptlimit=500)
at 14:10:10 also returned none, with server watermark 14:10:05.
That is a rolling query, not a permanent archive. No inference of weak
uplink power follows from its silence. The addressed replies and
independent received audio establish much more.

These are predominantly line-of-sight satellite paths. They do not
determine the HF ionospheric state, separate polarization rotation
from fading, calibrate receiver sensitivity in dBm, establish FT8
delivery or demonstrate a Matrix message. Keep the
[separate terrestrial study](hf-ft8-replay.md) distinct.
