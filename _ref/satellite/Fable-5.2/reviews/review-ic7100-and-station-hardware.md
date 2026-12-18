# Review: IC-7100 and single-radio station hardware for computer-controlled linear-transponder work

17 December 2026 · Scope: what an Icom IC-7100 station (radio, computer clock,
audio path, position, antennas, a possible second receiver) can and cannot do
for Doppler-compensated weak-signal work through V/U and U/V linear
transponders; full-duplex radios as context only · Method: eleven web
searches, after which the search allowance shared with the other reviews was
exhausted; about 65 direct fetches of addresses known or returned by those
searches, seven of which failed; nine PDFs converted to text locally (Icom
basic manual and service manual, two laboratory reports, two datasheets, two
AMSAT articles, one SatPC32 setup guide) and one scanned page read as an
image; arithmetic by
[script](scripts/review-ic7100-and-station-hardware-numbers.py)
([output](scripts/review-ic7100-and-station-hardware-numbers.out.txt)).
Source code and the full Icom manual were read through a summarising fetch
tool or a third-party page transcription, not line by line; where that
matters it is said. Because searching stopped early, operator practice,
antennas and preamplifier sequencing are thinly sourced. A source not found
is not evidence that none exists.

## Summary

1. **The IC-7100 is a single-receiver, half-duplex radio with no satellite
   mode.** Its 144 and 430 MHz transmit and receive paths share one first
   mixer and one first local oscillator `[documentation]`. Operators work
   satellites with it by cross-band split under computer control
   `[operator report]`. The manual pages opened describe split with VFO A
   receiving and VFO B transmitting but do not say in words that the two may be
   on different bands.
2. **Its synthesiser has no phase-locked loop.** The first local oscillator is
   an AD9951 DDS clocked at nine times a 41.344 MHz TCXO, followed by frequency
   doublers (×4 in total at 144 MHz, ×8 at 430 MHz) `[documentation]`. There is
   therefore no loop lock time on a small frequency step. Whether a step is
   phase-continuous at RF, and whether the receiver mutes, is not documented
   and no measurement was found.
3. **The transmit frequency can be written while receiving in two ways.** The
   2013 manual offers only VFO select or exchange (command 07) followed by a
   frequency write (05). Hamlib's source says newer IC-7100 firmware
   implements commands 25 and 26, which address the unselected VFO directly,
   and wfview's definition of the radio lists them `[documentation]`. The
   firmware version that added them was not found. Operators report that an IC-7100 accepts frequency changes while
   transmitting `[operator report, two posts]`; the manual pages opened are
   silent.
4. **Measured turnaround is 30 ms transmit-to-receive and 22 ms
   receive-to-transmit on SSB** `[measured: ARRL Lab, one unit, same band]`.
   The round trip of a station's own signal through a low-orbit transponder is
   3 to 31 ms `[derived]`. A single IC-7100 therefore cannot hear its own
   signal, even its tail. Cross-band turnaround was not measured by anyone
   found.
5. **Lowest power.** The specification gives 2 W as the minimum on 144 and
   430 MHz; the ARRL Lab measured 1.4 W and 0.9 W `[measured, one unit]`.
   Anything lower comes from reduced audio drive or an attenuator. Keyed at
   minimum power the radio still draws 4.7 A, about 50 W more heat than in
   receive `[measured current; derived heat]`, so low power does not remove
   transmit heating of the reference.
6. **Frequency.** ±0.5 ppm is ±73 Hz at 145.9 MHz and ±218 Hz at 435 MHz
   `[derived]`; the service adjustment tolerance is ±30 Hz at 440 MHz
   `[documentation]`. There is a user "REF Adjust" setting and no external
   reference input `[documentation]`. In a loop through an inverting
   transponder a station's own reference error appears multiplied by the sum
   of the two frequencies, ±291 Hz at ±0.5 ppm `[derived]`.
7. **Timing.** Sources disagree on Internet NTP accuracy: about 1 ms (NIST
   abstract), ±30 ms typical and ±100 ms worst (GPSD), 5 to 100 ms (NTP FAQ)
   `[documentation]`. A default stand-alone Windows clock is not specified to
   any sub-second accuracy `[documentation]`. At 100 to 300 Hz/s, 30 ms is 3 to
   9 Hz and 1 s is 100 to 300 Hz `[derived]`. The latency of the radio's audio
   and command paths has not been measured in any source found.
8. **Position.** A GPS fix contributes under 0.3 Hz; the centre of a
   six-character locator can be 4 km from the station, worth up to 28 to
   112 Hz at 435 MHz near closest approach `[derived, simplified geometry]`.
9. **Tracking programs step the radio.** Gpredict's default cycle is 1 s and
   SatPC32 computes in 1 s steps `[documentation]`; at 34 to 300 Hz/s a 1 s
   step leaves a 34 to 300 Hz sawtooth `[derived]`.
10. **A second receiver is the only way to hear the downlink while
    transmitting.** Documented practice is a 2 m/70 cm diplexer ahead of the
    70 cm receiver, typically 60 dB `[operator report: AA2TX]`. The third
    harmonic of a 145.8 to 146.0 MHz uplink is 437.4 to 438.0 MHz `[derived]`,
    1.8 to 2.1 MHz above the RS-44 and FO-29 downlink passbands `[derived from
    AMSAT table of 31 October 2026]`: inside the receiver's front end, outside
    its channel.

## 1. The radio as documented and as measured

Two laboratory reports were opened: the ARRL Lab table in QST for July 2014
(serial 02001506) and Adam Farson's report, issue 3 of 9 September 2014
(tests of August 2013 on serial 02001066). Each is one unit. Neither measures
frequency accuracy, drift, command latency or audio latency
`[review inference from reading both]`. The RSGB RadCom review was not found
in one search, and the Sherwood table was not opened.

| Item | Icom documentation | Measured |
| --- | --- | --- |
| Coverage | Receive 0.03–200 and 400–470 MHz; transmit on the amateur bands 1.8–54, 144–148 and 430–450 MHz (US version, as tabulated by QST) `[documentation]` | As specified `[measured: ARRL]` |
| Power, 144 MHz | 2 to 50 W, continuously adjustable, at 13.8 V and 25 °C `[documentation: full manual p. 21-2; basic manual p. 1-3]` | 1.4 to 44 W `[measured: ARRL]`; 37 W at the 70 % setting, 53 W at 100 % `[measured: AB4OJ]` |
| Power, 430 MHz | 2 to 35 W `[documentation]` | 0.9 to 33 W `[measured: ARRL]`; 26 W at 70 %, 38 W at 100 % `[measured: AB4OJ]` |
| Frequency stability | Less than ±0.5 ppm from 5 minutes after power-on, 0 to +50 °C, stated for the 430 MHz band `[documentation: full manual, service manual]` | No laboratory figure |
| Resolution | 1 Hz `[documentation]` | Not tested |
| Receiver | Triple conversion: 124.487 MHz, 455 kHz, 36 kHz; DSP at the 36 kHz IF `[documentation]` | — |
| Sensitivity, 144/430 MHz | SSB/CW 0.11 µV for 10 dB S/N with preamplifier `[documentation]` | Noise floor in 500 Hz: −134/−143 dBm (144 MHz, preamp off/on) and −132/−143 dBm (432 MHz) `[measured: ARRL]`; −133/−142 and −128/−139 dBm `[measured: AB4OJ]` |
| Noise figure | Not specified | 13/4 dB at 144 MHz and 15/4 dB at 432 MHz, preamp off/on `[measured: ARRL]`; 13.7/4.7 and 16/5 dB `[measured: AB4OJ]` |
| SSB receive filter | 2.4 kHz: over 2.4 kHz at −6 dB, under 3.4 kHz at −40 dB, sharp shape `[documentation]` | −6 dB points 90 and 2895 Hz `[measured: ARRL]`; −2 dB at 2700 Hz, −22 dB at 2800 Hz `[measured: AB4OJ]` |
| SSB transmit audio | WIDE 100–2900, MID 300–2700, NAR 500–2500 Hz by default `[documentation, as already cited in docs/fast-radio-capacity.md]` | −6 dB points through the USB input: 73–2960, 236–2733 and 449–2540 Hz `[measured: AB4OJ]` |
| Spurious and harmonics, 144/430 MHz | Below −60 dB `[documentation]` | 67 dB at 144 MHz, 63 dB at 432 MHz `[measured: ARRL]` |
| Carrier and unwanted sideband | More than 50 dB `[documentation]` | More than 70 dB `[measured: ARRL]`; below −80 dBc at 14.1 MHz `[measured: AB4OJ]` |
| Turnaround | Not specified | Transmit to receive 30 ms (S9 signal, fast AGC, to 50 % audio); receive to transmit 22 ms SSB, 13 ms FM `[measured: ARRL]` |
| Supply current | Transmit 22 A at 100 W; receive 1.2 A at maximum audio `[documentation, as tabulated by QST]` | 19 A at 100 W; 4.7 A at minimum RF output; 0.87 A receiving `[measured: ARRL]` |
| Reciprocal mixing at 2 kHz | — | 73 dB at 144.1 MHz, 71 dB at 432.1 MHz `[measured: AB4OJ]` |

Other documented points that bear on computer control:

- **Antenna connectors.** Two: one for HF and 50/70 MHz, one shared by 144 and
  430 MHz `[documentation]`. Separate 2 m and 70 cm antennas therefore need a
  diplexer at the radio.
- **Modes.** LSB and USB each have a data variant; the modulation source in
  data mode is set by "DATA MOD" (microphone, ACC, both or USB; default ACC)
  and the USB input level by "USB MOD Level" (default 50 %)
  `[documentation]`. Whether the transmit bandwidth setting applies in data
  mode was not established on the pages opened.
- **AGC.** Fast, mid and slow with adjustable time constants, and off by menu
  `[measured report text: AB4OJ]`. The CI-V command listed for AGC selects
  fast, mid or slow only `[documentation, transcription]`. The ARRL Lab noted
  that strong nearby signals reduced receiver output even with AGC off
  `[measured: one unit, qualitative]`.
- **Audio over USB.** Receive audio and transmit modulation pass over the same
  USB cable as control `[documentation]`. The interface parts are a TUSB2046B
  hub, two CP2102 serial bridges and a PCM2901E audio codec
  `[documentation: service manual parts list]`. The connector can instead
  carry a 12 kHz IF signal intended for DRM `[documentation]`; its bandwidth
  and AGC behaviour were not found.
- **CI-V.** 300, 1200, 4800, 9600 or 19200 baud or automatic; default address
  88 hex; the first virtual serial port carries CI-V, the second carries the
  RTTY decoder, DV data or forwarded GPS sentences `[documentation]`. No
  faster USB-only rate appears in the basic manual's settings list, and Hamlib
  caps the radio at 19200 baud `[documentation]`.
- **Keying.** Transmit can be commanded by CI-V command 1C 00, by the ACC
  socket's send lines, by the microphone or by VOX `[documentation]`. The
  basic manual's connector settings list shows no keying by a USB serial
  control line `[documentation: absence by text search]`. The evaluation
  report remarks that the CI-V keying command has caused trouble with some
  programs `[operator report: AB4OJ]`.
- **Protection of external equipment.** A "TX Delay" of off or 10 to 30 ms can
  be set separately for HF, 50, 144 and 430 MHz; a send output on the ACC
  socket (VSEND for 144/430 MHz) sinks up to 200 mA; a PTT lock inhibits
  transmission; a time-out timer offers 3 to 30 minutes `[documentation]`.
- **Heat.** The manual gives no duty-cycle figure. It warns that the rear
  panel becomes hot in long continuous operation and that airflow must not be
  obstructed `[documentation]`. The QST reviewer advises ensuring cooling air
  for digital modes at full duty `[operator report in a lab review]`. One unit
  reached 46 °C at its hottest point after several minutes key-down at 100 W,
  from a 32 °C average case temperature `[measured: AB4OJ, one unit]`.

## 2. How the frequency is made

The service manual's circuit description gives the whole chain
`[documentation]`:

- One reference, X2001, at 41.344 MHz. The text calls it a crystal oscillator
  and the frequency diagram labels it a TCXO; the parts list gives Icom part
  CR-932, marked TTS27VSC-A7. A control line named REFV carries a
  reference-adjustment voltage from the processor. The repository's oscillator
  note records that no source named the part; this is the part designation,
  though not a datasheet.
- Second local oscillator: the reference tripled, 124.032 MHz.
- First local oscillator: the reference multiplied by nine, 372.096 MHz,
  filtered by a SAW filter and used as the clock of an AD9951 DDS. The DDS
  output (38.62 to 77.24 MHz in the text, up to 81.12 MHz in the frequency
  diagram) is doubled once for HF, twice for 30 to 200 MHz
  and three times for 400 to 470 MHz, giving a first LO 124.487 MHz above the
  operating frequency. No phase-locked loop appears in the description.
- Third local oscillator: the reference divided by four, 10.336 MHz, clocking
  an AD9837 DDS that produces 419 kHz in receive and 491 kHz in transmit.
- The 36 kHz IF is digitised by an AK4621 codec (24 bit, 192 kHz) and
  processed in a TMS320C6745.
- The same first mixer serves VHF/UHF transmit and receive.

What follows from that `[review inference unless labelled]`:

- **No lock time.** A DDS changes frequency by changing its phase increment,
  so a small step has no PLL settling. This is an inference from the
  architecture; nobody found has measured an IC-7100 frequency step.
- **Granularity.** With a 32-bit tuning word the DDS step is 0.087 Hz, which
  the multipliers turn into 0.35 Hz of first-LO step at 144 MHz and 0.69 Hz
  at 430 MHz `[derived]`. The radio's 1 Hz steps must therefore be completed
  by the third LO (0.039 Hz step with a 28-bit word `[derived]`) or in the
  DSP. Both word lengths are recalled from the Analog Devices datasheets,
  which could not be opened in this pass.
- **Phase continuity is undetermined.** It depends on whether the firmware
  clears the DDS phase accumulator on an update, and on whether the first and
  third oscillators are updated at the same instant. The processor's port list
  shows separate strobe lines for the two DDS devices `[documentation]`, so a
  1 Hz step may be made of two updates that are not simultaneous. No published
  measurement of step transients on any Icom radio was found.
- **Band changes are a different event.** Moving a VFO between 145 and
  435 MHz changes the multiplier path, the LO band-pass filter (one filter
  covers 115.5 to 148 MHz, another 400 to 470 MHz `[documentation]`) and the
  front end. A step inside 144 to 148 MHz changes none of these.
- **Everything scales from one reference.** A fractional error of the TCXO
  appears as the same fractional error of the RF frequency on every band, in
  transmit and receive.

The QST review found transmitted noise about 5 dB higher at 1 kHz from the
carrier than the IC-7000, with noise spurs at ±3.5 kHz in the keying-sideband
test, and remarks that serious VHF/UHF weak-signal operators would want
better phase noise `[measured: one unit; reviewer's opinion]`.

**Calibration and reference input.** The service procedure adjusts the
reference with the radio transmitting on 440.000000 MHz to within ±30 Hz
`[documentation]`, which is ±0.068 ppm `[derived]`. The user menu has "REF
Adjust", 0 to 100 %, for zero-beating a standard signal `[documentation]`;
its step size in hertz was not found. No external reference connector or
setting appears in the basic manual, the settings list or the service
manual's oscillator description `[documentation: absence]`.

## 3. Frequency accuracy and drift at 145 and 435 MHz

The repository's oscillator research
(`_ref/oscillator/Fable-5.2/31-tcxo-transceivers.md` and its `README.md`)
is not repeated here. Converted to hertz `[derived by the script from that
note's figures]`:

| State (figures are for the ±0.5 ppm class; most are single units, several not IC-7100s) | 145.9 MHz | 435.6 MHz |
| --- | --- | --- |
| Offset at the specification limit, ±0.5 ppm | ±73 Hz | ±218 Hz |
| Offset at the service adjustment tolerance, ±0.068 ppm | ±10 Hz | ±30 Hz |
| Settled and receiving, ≤0.02 ppb/s | ≤0.003 Hz/s | ≤0.009 Hz/s (≤7.8 Hz in a 900 s pass) |
| Warm-up or intermittent transmit, 0.05–0.3 ppb/s | 0.007–0.044 Hz/s | 0.022–0.13 Hz/s |
| One IC-7100, minutes 5–10 after power-on, 0.23 ppb/s, 70 ppb in total | 0.034 Hz/s, 10 Hz | 0.10 Hz/s, 30 Hz |
| Key-down or fan switching, 1.0–1.6 ppb/s for 15–60 s | 0.15–0.23 Hz/s | 0.44–0.68 Hz/s |
| 203 ppb in five minutes key-down (one IC-705 at 10 W) | 30 Hz | 88 Hz |

Three points for satellite work:

- **Offset dominates, not slew.** The fastest oscillator rate above is 150 to
  450 times slower than a 100 to 300 Hz/s Doppler rate `[derived]`. The
  uncalibrated offset, tens to a few hundred hertz, is the same size as the
  Doppler error from a timing error of 0.1 to 1 s (section 7).
- **The specification's conditions are narrow.** It starts five minutes after
  power-on and covers 0 to +50 °C `[documentation]`; the radio is usable from
  −10 to +60 °C `[documentation]`, so an outdoor or portable station can be
  outside the range the figure covers.
- **Low transmit power does not mean low transmit heating.** At minimum RF
  output the supply current is 4.7 A against 0.87 A in receive
  `[measured: ARRL, band not stated]`, about 51 W of extra dissipation
  `[derived]`. The oscillator note's observation that an IC-7300 drifted the
  same at 0 % and 100 % drive points the same way. No IC-7100 key-down trace
  exists in either record.

How a station's own error enters a link `[derived]`:

- Station A transmitting and station B receiving, each ±0.5 ppm: up to
  73 + 218 = 291 Hz between them, on a V/U or a U/V transponder.
- One station receiving its own signal through an **inverting** transponder:
  the error is its fractional error times the **sum** of the two frequencies,
  ±291 Hz at ±0.5 ppm. Through a non-inverting transponder it is the
  difference, ±145 Hz. All the V/U and U/V transponders in AMSAT's table of
  31 October 2026 are inverting `[documentation]`.
- The satellite's own translation error adds to both and is outside this
  review. One AMSAT Journal article says the uplink-to-downlink relationship
  has to be calibrated per satellite to about 25 Hz for natural-sounding SSB
  and retouched a few times a year `[operator report: WA4SCA 2010]`.

## 4. Satellite operation with one IC-7100

**No satellite mode, no full duplex.** The word "satellite" does not occur in
the 96-page basic manual, the service manual, the QST review or the AB4OJ
report `[documentation: text search]`. The command 16 list in the 2013 full
manual has no satellite item `[documentation, transcription]`. wfview's
definition of the radio declares one receiver and no satellite memories
`[documentation]`. The shared first mixer and single first LO (section 2)
make simultaneous transmit and receive impossible in this design
`[review inference from documentation]`.

**Split.** With split on, the radio receives on VFO A and transmits on VFO B;
the XFC key monitors or adjusts the transmit frequency; quick-split, split
offset and split lock are options `[documentation: full manual p. 6-6 area,
transcription; basic manual]`. The manual's example is within one band. That
the two VFOs can hold different bands in split is implied by the satellite
use below and by the predecessor radios, not stated on the pages opened. A
bench check takes a minute.

**CI-V commands that matter** `[documentation: full manual section 20,
transcription; wfview rig file]`:

| Purpose | Command |
| --- | --- |
| Read or set the selected VFO's frequency | 03 / 05 (00 for transceive) |
| Select VFO A, select VFO B | 07 00, 07 01 |
| Equalise, exchange VFO A and B | 07 A0, 07 B0 |
| Split off/on, duplex | 0F |
| RF power, 0–255 | 14 0A |
| AGC fast/mid/slow | 16 12 |
| Data mode | 1A 06 |
| Transmit/receive | 1C 00 |
| RIT | 21 (later firmware, per wfview) |
| Selected / unselected VFO frequency and mode | 25 00/01, 26 00/01 (later firmware) |

The 2013 manual's table ends at command 20 on the pages opened; 21, 25 and 26
are absent `[documentation, transcription]`. Hamlib's Icom driver carries a
comment that the IC-7100, with the IC-7600, IC-7700 and IC-7800, has newer
firmware implementing 25 and 26, and its IC-7100 entry marks them "possibly"
supported, so it probes at start-up `[documentation: Hamlib master, read
17 December 2026]`. wfview's IC-7100 definition (file version 2.11) lists
both as readable and writable `[documentation]`. flrig's IC-7100 driver does
not use them; it selects VFOs with 07 and returns a cached value for the VFO
not in use `[documentation]`. The firmware release that added them was not
found; the Icom firmware notes were not reachable without search.

**What software does without command 25.** Hamlib sets the split transmit
frequency by exchanging the VFOs, writing, and exchanging back; for radios
without an exchange it turns split off, selects the transmit VFO, writes,
reselects and turns split on again, a path its own comment calls broken if
the user changes split at the radio `[documentation]`. A 2011 report to the
Hamlib list, about an IC-910, says each exchange interrupted reception for a
fraction of a second `[operator report, different radio]`. SatPC32's FAQ
likewise says that toggling VFOs on each Doppler update briefly mutes receive
audio on a half-duplex receiver `[documentation]`. No description of what an
IC-7100 does to its audio during a VFO exchange was found.

**Known issues in Hamlib's IC-7100 entry** `[documentation]`: the
transmit-power ranges read 2 to 100 W on 2 m and 2 to 75 W on 70 cm, with an
optional 1240 MHz range, none of which matches the manual (they resemble the
IC-9100); reading the active VFO is commented out, so Hamlib tracks VFO state
by assumption; power-status reading is marked unsupported. Search summaries
that were not opened mention a commit removing MAIN/SUB VFOs from the entry
and a third-party report of Hamlib leaving the radio on VFO B.

**Frequency change while transmitting.** Two posts on the AMSAT mailing list
in 2019 say yes: one that SatPC32 does change an IC-7100's transmit frequency
during transmission, unlike Yaesu radios where it waits for receive; one that
Icom radios in general accept it, written from IC-910H experience, adding
that a friend holds a satellite VUCC earned with an IC-7100
`[operator report, two authors]`. Gpredict's half-duplex mode writes the
uplink frequency once per cycle while PTT is on `[documentation]`. The manual
pages opened say nothing either way, and nobody has published what the
transmitted signal does at the instant of a step.

**How the tracking programs treat such a radio.**

- *SatPC32*: version 12.8a (2010) advertised "virtual" VFO tracking for
  half-duplex radios including the IC-706 and IC-7000
  `[documentation: AMSAT Journal advertisement]`. A search summary of a 2014
  list thread, not opened, says the IC-7100 is run as an IC-7000 with its own
  CI-V address at 19200 baud after a fix to the receive/transmit status
  check. The program computes in one-second steps, and an "SSB/CW interval"
  setting withholds updates below a chosen change `[documentation: FAQ; W4ATC
  guide for an IC-9700]`.
- *Gpredict* `[documentation: source, by summary]`: its half-duplex
  transceiver type sends the downlink frequency while PTT is off and the
  uplink frequency while PTT is on, reading PTT from the radio each cycle.
  The default cycle is 1000 ms, adjustable from 10 ms. Its FT-817-style
  "toggle" types write the uplink to the split VFO only while PTT is off, at
  most every 10 s in automatic mode, and not at all during a transmission.
  Doppler is computed for the current time with no look-ahead. One 2018 forum
  thread about the IC-7100 contains a request for help and no answer of
  substance.
- A consequence of the first Gpredict type on a cross-band pair, read from
  the code and not tested: the radio begins transmitting before the program
  has noticed PTT and written the uplink frequency, unless split is already
  directing transmission to the other VFO `[review inference]`.

**How operators cope without hearing themselves.** The one detailed account
opened is for an FT-817, also half-duplex: uplink VFO fixed, downlink VFO in
split, tune the receiver 5 to 6 kHz either way to find the reply, and ask for
long calls; 5 W and about 6 dB of antenna gain sufficed on FO-29
`[operator report: KO4MA, AMSAT Journal, January/February 2005]`. The
long-standing guidance is that the ideal is to tune both links so the
frequency at the satellite is constant, which needs computer control
`[operator report: KB5MU 1994, updated 1999]`. No account specific to an
IC-7100 on a linear transponder was opened.

## 5. Turnaround, steps and the station's own echo

| Event | Figure | Label |
| --- | --- | --- |
| PTT release to 50 % receive audio, same band | 30 ms | `[measured: ARRL, one unit]` |
| PTT to RF, SSB / FM | 22 ms / 13 ms | `[measured: ARRL, one unit]` |
| Optional added transmit delay | 10–30 ms per band | `[documentation]` |
| Full break-in CW at 25 wpm: receiver recovery described as virtually instantaneous | no figure | `[operator report: AB4OJ, one unit, by ear]` |
| Cross-band split turnaround (435 MHz receive, 145 MHz transmit) | not found | — |
| Receiver mute or transient on a 1 Hz step | not found | — |
| Round trip of own signal, satellite overhead, 400 / 800 / 1500 km | 2.7 / 5.3 / 10 ms | `[derived]` |
| Round trip, satellite at the horizon, 400 / 800 / 1500 km | 15 / 22 / 31 ms | `[derived]` |

The echo of a transmission ends 3 to 31 ms after the transmission does, and
the receiver needs 30 ms to recover even without a band change. On a single
IC-7100 the echo is over before the receiver is listening, in every geometry
except marginally at the horizon of the highest linear satellites, where the
two figures meet `[review inference from measured and derived figures]`.
Transponder delay is not included and would have to be many milliseconds to
change this.

## 6. Audio path and sample clocks

- **Codec.** PCM2901E: USB 1.1 full speed, 16 bit, playback at 32, 44.1 or
  48 kHz, record at 8 to 48 kHz; playback is adaptive and record is
  asynchronous; filter delay 17.4 samples (record) and 14.3 samples
  (playback), 0.36 and 0.30 ms at 48 kHz; its clock is a 12 MHz source
  specified only to ±500 ppm `[documentation: TI datasheet; delays derived]`.
- **Two clocks, neither the TCXO.** The record sample rate comes from the
  codec's own 12 MHz crystal, and the playback rate follows the computer's USB
  data rate `[documentation]`. Neither is tied to the 41.344 MHz reference. A
  50 ppm sample-clock error moves a 1500 Hz tone by 0.075 Hz and a 2800 Hz
  tone by 0.14 Hz; the datasheet limit of 500 ppm would be 0.75 and 1.4 Hz
  `[derived]`. The actual crystal tolerance in the radio was not found.
- **Inside the radio** the received audio leaves the DSP codec as an analogue
  signal and passes low-pass filters at 16 kHz and 3.5 kHz on the way to the
  audio output circuits `[documentation: service manual]`. The USB codec is a
  separate device, so the USB audio is a re-digitised analogue signal; its
  exact tap point was read from the block diagram and not traced on the
  schematic `[review inference]`.
- **Operating-system buffering.** Windows shared-mode streams use 10 ms
  buffers by default; before Windows 10 the audio engine added about 6 to
  12 ms on render `[documentation: Microsoft]`. PipeWire's documented default
  quantum is 1024 frames at 48 kHz, 21 ms, with a range of 32 to 8192
  (0.7 to 171 ms) `[documentation; durations derived]`.
- **Radio latency.** The DSP filter delay in receive and the modulator delay
  in transmit are not given anywhere. The ARRL turnaround figures bound the
  sum of switching and processing at about 22 ms (transmit start) and 30 ms
  (receive recovery) on one unit `[review inference]`.
- **Total.** A fixed end-to-end latency of roughly 35 to 60 ms each way is a
  reasonable expectation from these parts, and more with large audio buffers
  `[review inference; no measurement]`. It is constant for a given
  configuration and can in principle be calibrated, but a half-duplex radio
  cannot loop back through itself.

## 7. Command timing and stepped tuning

- A frequency write and its acknowledgement occupy 17 bytes, 8.9 ms at
  19200 baud; the select-write-select sequence needed without command 25
  occupies 43 bytes, 22 ms; at 4800 baud these are 35 and 90 ms `[derived:
  serial arithmetic only]`. The radio's processing time, the echo and the USB
  bridge add to this and were not found measured. Hamlib's defaults for this
  radio are a 700 ms timeout and three retries, so one failing command can
  block for 2.8 s `[documentation; derived]`.
- The instant at which a commanded frequency takes effect is therefore
  uncertain by at least several milliseconds and plausibly tens
  `[review inference]`.
- Stepping at a fixed interval leaves a sawtooth error of (Doppler rate) ×
  (interval) `[derived]`:

| Doppler rate | 1 s | 100 ms | 20 ms |
| --- | --- | --- | --- |
| 34 Hz/s (145.9 MHz, 800 km, overhead, closest approach) | 34 Hz | 3.4 Hz | 0.7 Hz |
| 72 Hz/s (145.9 MHz, 400 km) | 72 Hz | 7.2 Hz | 1.4 Hz |
| 100 Hz/s (brief; about 435.6 MHz at 800 km) | 100 Hz | 10 Hz | 2 Hz |
| 214 Hz/s (435.6 MHz, 400 km) | 214 Hz | 21 Hz | 4.3 Hz |
| 300 Hz/s (brief, upper) | 300 Hz | 30 Hz | 6 Hz |

  The rates are a simplified overhead fly-by (straight line, circular speed,
  non-rotating Earth) and stand in for the other reviews' orbit work. An
  AMSAT Journal table gives maximum one-way shifts of ±3.0 kHz at 145.9 MHz
  and ±9.0 kHz at 436 MHz for 800 km `[operator report: WA4SCA 2010]`; the
  simplified figure here is ±3.2 and ±9.6 kHz `[derived]`.
- If the radio is **not** retuned while keyed, the uplink moves by the rate
  times the word length: 170 to 1500 Hz over 5 s and 440 to 3900 Hz over 13 s
  at the peak rates above `[derived]`.
- If the radio is held fixed and the correction made in the audio, Doppler
  crosses a 1 kHz audio span in 30 s at 34 Hz/s, 14 s at 72 Hz/s and 3 to 5 s
  at 214 to 300 Hz/s `[derived]`.

## 8. Station clock

| Clock source | Stated accuracy | Source |
| --- | --- | --- |
| NTP over the Internet | "about 5ms to 100ms" | `[documentation: NTP FAQ]` |
| NTP over the Internet | ±30 ms typical, ±100 ms worst (asymmetric routes, cable modems) | `[documentation: GPSD Time Service HOWTO]` |
| NTP over a wide-area network | asymmetry usually limits it to about 1 ms | `[measured, abstract only: Novick and Lombardi 2015]` |
| NTP on a quiet LAN | within 1 ms | `[documentation: NTP FAQ]` |
| GPS serial sentences without PPS | not much better than 1 s; receiver delays of several hundred ms that vary | `[documentation: GPSD HOWTO]` |
| GPS PPS over RS-232 | about ±1 µs with kernel PPS, ±5 µs without | `[documentation: GPSD HOWTO]` |
| GPS PPS through a USB 1.1 adapter | about ±1 ms | `[documentation: GPSD HOWTO]` |
| Windows before 10/2016 | only "loosely accurate" time; tighter accuracy unsupported | `[documentation: Microsoft]` |
| Windows 10 and later | 1 s, 50 ms or 1 ms achievable under stated conditions (configured servers, bounded latency and hops) | `[documentation: Microsoft]` |

The three NTP figures do not agree, and the lowest is from an abstract whose
measurements were on controlled networks. The chrony FAQ makes the point that
a client cannot know its own accuracy: half the root delay bounds the error
from asymmetry `[documentation]`.

Defaults matter more than capability:

- ntpd and chrony poll between 64 and 1024 s by default; ntpd steps the clock
  for offsets above 128 ms, accepts a server after about five minutes and can
  take hours to settle its frequency correction `[documentation]`.
- systemd-timesyncd polls between 32 and 2048 s `[documentation]`.
- A stand-alone Windows machine's registry defaults are a 604,800 s special
  poll interval, constrained since build 1703 to between 1024 and 32,768 s,
  with the clock set directly once the offset exceeds 1 s `[documentation]`.
  The WSJT-X guide asks for UTC within ±1 s, calls the built-in Windows
  facility usually inadequate, and warns against tools that correct in
  periodic steps `[documentation]`.
- Between synchronisations an undisciplined 20 ppm clock moves 20 ms in
  1024 s and 0.66 s in 32,768 s `[derived]`.
- The IC-7100 can forward sentences from a GPS receiver on its data jack to
  its second serial port, and can set its own clock from them
  `[documentation]`. That is a sentence-only source, with the one-second-class
  accuracy of the fourth row.

A timing error becomes a frequency error of (Doppler rate) × (error)
`[derived]`:

| Rate | 1 ms | 10 ms | 30 ms | 100 ms | 1 s |
| --- | --- | --- | --- | --- | --- |
| 34 Hz/s | 0.03 Hz | 0.3 Hz | 1.0 Hz | 3.4 Hz | 34 Hz |
| 72 Hz/s | 0.07 Hz | 0.7 Hz | 2.1 Hz | 7.2 Hz | 72 Hz |
| 100 Hz/s | 0.1 Hz | 1 Hz | 3 Hz | 10 Hz | 100 Hz |
| 214 Hz/s | 0.2 Hz | 2.1 Hz | 6.4 Hz | 21 Hz | 214 Hz |
| 300 Hz/s | 0.3 Hz | 3 Hz | 9 Hz | 30 Hz | 300 Hz |

The clock error, the audio latency of section 6 and the command latency of
section 7 add as times before they are multiplied by the rate. SatPC32's FAQ
makes the same point from the other side: one second of clock error changes
its results more than four weeks of element age `[documentation]`.

## 9. Station position

For a small displacement d of the station, the range rate changes by at most
d times the angular rate of the line of sight, so the frequency error is at
most (f/c) × d × (angular rate) `[derived]`. At closest approach of an
overhead pass the angular rate is about 0.019, 0.0093 and 0.0047 rad/s for
400, 800 and 1500 km `[derived, simplified geometry]`.

| Position error | 145.9 MHz | 435.6 MHz | Equivalent time shift |
| --- | --- | --- | --- |
| 10 m (GPS-class) | 0.02–0.09 Hz | 0.07–0.28 Hz | 1–2 ms |
| 100 m | 0.2–0.9 Hz | 0.7–2.8 Hz | 14–17 ms |
| Centre-to-corner of an 8-character locator, 0.40 km at 45° latitude | 0.9–3.8 Hz | 2.8–11 Hz | 56–70 ms |
| Centre-to-corner of a 6-character locator, 4.0 km at 45° latitude | 9–37 Hz | 28–112 Hz | 0.56–0.70 s |

Ranges run from 1500 km to 400 km altitude. These are upper bounds at the
worst moment of an overhead pass; away from closest approach and on low
passes the effect is smaller. A six-character locator is thus a
half-second-class error and an eight-character one a 60 ms-class error; only
a surveyed or GPS position is negligible `[review inference]`. Antenna height
enters the same way: 100 m of height error is at most the 100 m row, and
usually much less, because a vertical offset is nearly along the line of
sight when the satellite is high `[review inference]`. The IC-7100 stores a
"my position" with altitude that can be read over CI-V
`[documentation, transcription]`; its use by tracking software was not
examined.

## 10. Hearing the downlink while transmitting: a second receiver

**What goes wrong.** AMSAT's desense note by AA2TX describes the receiver or
its preamplifier being overloaded by the station's own transmitter, as loss
of sensitivity, noise or intermodulation present only while transmitting, and
names 2 m transmit with 70 cm receive as the common case
`[operator report]`. AMSAT's index page attributes the overload to the third
harmonic `[documentation: AMSAT page updated 15 February 2026]`; the note
itself gives no levels.

**The arithmetic** `[derived]`:

- 3 × (145.800 to 146.000) = 437.400 to 438.000 MHz, inside the 435 to
  438 MHz satellite segment.
- RS-44 (uplink 145.935–145.995, downlink 435.610–435.670): harmonic at
  437.805–437.985 MHz, 2.1 MHz above the passband. FO-29 (145.900–146.000 up,
  435.800–435.900 down): 437.700–438.000 MHz, 1.8 MHz above. Frequencies from
  AMSAT's table dated 31 October 2026 `[documentation]`.
- So for these two the harmonic is not in the wanted channel. It is inside
  any 70 cm preamplifier and inside a wideband dongle's tuner bandwidth.
- If the harmonic sat at the ARRL-measured 67 dB below carrier (a worst-case
  spurious figure for one unit, not a third-harmonic measurement), it would be
  −20 dBm at the connector at 50 W and −36 dBm at 1.4 W.
- For U/V transponders (70 cm up, 2 m down) there is no harmonic relation;
  the fundamental and the transmitter's wideband noise remain.

**Documented remedy** `[operator report: AA2TX]`: a 2 m/70 cm diplexer with
its common port to the antenna and its 70 cm port to the preamplifier or
receiver; choose at least 60 dB between ports; said to cope with 100 W or
more on a 2 m antenna; antenna separation of 10 to 20 feet as the alternative;
reducing power also helps; corroded connectors can cause the same symptom.
Sixty decibels leaves the fundamental at −13 dBm from 50 W and −29 dBm from
1.4 W at the 70 cm port `[derived]`. No before-and-after measurement is given.

**Candidate second receivers** `[documentation]`:

| Device | Reference | Front end | Note |
| --- | --- | --- | --- |
| RTL-SDR Blog V3 | 1 ppm TCXO; initial offset 0–2 ppm, temperature drift 0.5–1 ppm | 8-bit ADC, no band filter, a diode clipper for strong signals | ±436 Hz per ppm at 435.6 MHz |
| FUNcube Dongle Pro+ | 0.5 ppm rated, "about 1.5 ppm" typical in the maker's tests | SAW filters for the 2 m and 70 cm amateur bands; 192 kHz output | Built for satellite reception |
| A second transceiver | as its specification | as its design | Not examined |

A dongle brings its own reference error, larger than the IC-7100's, and its
own sample clock. The oscillator research in the repository has two anecdotes
of TCXO dongles: one needing 15 to 30 minutes to settle, one within ±27 ppb
after hours (`31-tcxo-transceivers.md`). No write-up of a dongle used as the
downlink receiver beside an IC-7100 was opened, and the overload level of
either dongle was not found.

**Station layouts that follow** `[review inference]`: the IC-7100's single
VHF/UHF connector feeds a diplexer; the 2 m leg goes to the uplink antenna
and can carry an attenuator; the 70 cm leg, or a separate 70 cm antenna
behind a second diplexer, feeds the receiver. With the second receiver doing
all reception the IC-7100 never changes band and never swaps VFOs.

## 11. Antennas, feedline and preamplifiers

Only one omnidirectional design was read in full.

- **Parasitic Lindenblad for 70 cm** (AA2TX, AMSAT Proceedings 2006). A model
  predicts a right-hand circular pattern with most radiation below 30°
  elevation, a maximum of 7.47 dBic at 3° elevation when mounted 10 feet above
  real ground, and under 0.1 dB of azimuth ripple `[modelled: EZNEC]`. That
  maximum includes ground reflection and is not free-space gain. A sense
  antenna showed no measurable difference between horizontal and vertical
  components `[measured: one prototype]`. Contacts were made on SSB and FM
  through five satellites `[operator report]`.
- **Feedline.** In the same paper 50 W into about 100 feet of coax gave about
  30 W at the antenna at 436 MHz, 2.2 dB `[measured: one installation;
  derived loss]`.
- **Receive noise figure.** A loss ahead of the radio adds directly: 2.2 dB
  of feedline and the measured 4 to 5 dB with the internal preamplifier give
  6.2 to 7.2 dB; without the preamplifier, 15 to 18 dB `[derived]`. A
  mast-head preamplifier removes most of the feedline term; the script's
  example assumes a 1 dB, 20 dB-gain unit, an assumption and not a sourced
  figure.
- **Sequencing.** The hooks the IC-7100 documents are the per-band transmit
  delay, the VSEND output and the PTT lock (section 1). The evaluation report
  notes the PTT lock is for mast-head preamplifiers that lack transmit
  switching `[operator report: AB4OJ]`. No item for supplying a preamplifier
  through the coax appears in the basic manual `[documentation: absence]`.
- **A layout that avoids sequencing on V/U** `[review inference]`: with a
  diplexer, a 70 cm preamplifier sits in a leg that never carries the 2 m
  transmission, only the diplexer's leakage. It is then exposed only if the
  radio is ever keyed on 70 cm, which a U/V satellite requires.

Eggbeater, turnstile, quadrifilar and vertical antennas were not sourced in
this pass; the manufacturer page tried returned an error.

## 12. Getting below the minimum power

| Method | Reach | Label |
| --- | --- | --- |
| RF power control (front panel or CI-V 14 0A) | 1.4 W at 144 MHz, 0.9 W at 432 MHz at the minimum setting | `[measured: ARRL, one unit]` |
| Reduce audio drive below the ALC threshold | −10 dB gives 140 mW, −20 dB 14 mW, −30 dB 1.4 mW from 1.4 W | `[derived]` |
| Attenuator in the 2 m leg of a diplexer | the same figures, without touching receive | `[derived; review inference]` |
| Attenuator in a shared feedline | also attenuates reception | `[review inference]` |

Audio-drive reduction is how the AB4OJ tests set power through the USB
input `[measured practice]`. Its limit is that the radio's residuals stay
where they are: with carrier suppression of 70 dB relative to full output, a
signal 30 dB below 1.4 W is only about 25 dB above the residual carrier
`[derived; the 70 dB figure is an HF measurement at rated power]`. An
attenuator lowers signal and residuals together. No operator description of
attenuated linear-transponder uplinks was opened. The QO-100 guidelines show
the norm such a station would be working within: no downlink stronger than
the beacon, and monitoring of one's own downlink mandatory
`[documentation: AMSAT-DL, page dated 19 October 2018]`.

## 13. Full-duplex and other radios, for context

| Radio | Duplex and satellite features | Power, 144 / 430 MHz | Stability | Source |
| --- | --- | --- | --- | --- |
| IC-9700 | Full duplex, satellite mode with normal and reverse tracking, 99 satellite memories | 0.5–100 W / 0.5–75 W | ±0.5 ppm, −10 to +60 °C; 10 MHz input corrects a 49.152 MHz VCXO periodically and does not phase-lock it | `[documentation: Icom]`; reference behaviour from `31-tcxo-transceivers.md` |
| IC-9100 | 20 satellite memories | 2–100 W / 2–75 W | ±0.5 ppm, 0–50 °C, after 5 minutes | `[documentation: third-party transcription]` |
| IC-910H | 10 satellite memories | 5–100 W / 5–75 W | ±3 ppm; ±0.5 ppm with option CR-293 | `[documentation: third-party transcription]` |
| FT-847 | 12 satellite memories | up to 50 W / 50 W | ±2 ppm, 0–40 °C | `[documentation: third-party transcription]` |
| TS-2000 | — | 5–100 W / 5–50 W | ±0.5 ppm, −10 to +50 °C | `[documentation: third-party transcription]` |

The oscillator note records the IC-9700's measured behaviour: 83 ppb removed
in one step on engaging reference synchronisation, and fan-related swings of
about ±1 ppb/s on one unit. An external reference there reduces the offset
and leaves steps. Paired radios, SDR transceivers and QO-100 station
equipment were not researched beyond the AMSAT-DL guidelines; nothing is
claimed about them.

## 14. Error contributions side by side

At 435.6 MHz, near closest approach of an overhead pass, 100 to 300 Hz/s
unless stated. Rows are independent contributions, not a budget.

| Contribution | Moderate | Severe | Worst case found | Basis |
| --- | --- | --- | --- | --- |
| Radio reference offset | ±30 Hz (service tolerance) | ±218 Hz (specification) | unbounded outside 0–50 °C or in the first 5 minutes | `[documentation; derived]` |
| Reference movement during a 13 s word | ≤0.1 Hz (settled) | 0.3–1.7 Hz (warm-up, intermittent transmit) | 6–9 Hz (key-down or fan event, other radios of the class) | `[derived from the oscillator note]` |
| Computer clock | 0.1–0.3 Hz (1 ms) | 3–9 Hz (30 ms) | 10–30 Hz (100 ms); 100–300 Hz (1 s, default Windows or GPS sentences) | `[documentation; derived]` |
| Uncalibrated audio and command latency | 3.5–10 Hz (35 ms) | 6–18 Hz (60 ms) | 20–60 Hz (200 ms of buffering) | `[review inference; derived]` |
| Station position | ≤0.3 Hz (GPS) | 3–11 Hz (8-character locator) | 28–112 Hz (6-character locator) | `[derived, simplified]` |
| Stepped tuning during reception or transmission | 2–6 Hz (20 ms steps) | 10–30 Hz (100 ms) | 100–300 Hz (1 s program default) | `[derived]` |
| No retune during a 13 s word | — | — | 1300–3900 Hz | `[derived]` |

At 145.9 MHz every rate-driven row is one third of these.

## Implications for the four compensation routes

These are constraints and options. None has been tested on a radio.

**Route 1, open-loop prediction.** The station's contribution is fixed
offsets (reference, satellite translation) plus time-like errors (clock,
latency, position) multiplied by the Doppler rate. With GPS position and a
disciplined clock the time-like terms can be a few hertz at 435 MHz; with a
locator and a default Windows clock they are tens to hundreds of hertz
(section 14). The reference offset stays, ±30 to ±218 Hz at 435 MHz, unless
calibrated. Two implementation shapes are open. One steps the radio often; it
depends on undocumented step behaviour and on command timing. The other holds
the radio still for a word and moves the tone lattice in the audio; it is
limited by how fast Doppler crosses the passband (3 to 30 s per kilohertz near
closest approach) and needs the radio retuned between words. A one-way
paging-like link never needs transmit and receive in the same word, so half
duplex is not itself an obstacle here.

**Route 2, the beacon.** An IC-7100 can measure a 70 cm beacon only while it
is not transmitting, with a band change of unmeasured duration in between.
The measured beacon frequency contains the station's own reference error at
435 MHz (up to ±218 Hz) and the beacon's own error, so the absolute value
is not a Doppler measurement; the shape against time is. A second receiver
measures continuously but with a different reference from the transmitter.

**Route 3, the station's own signal.** Not possible with one IC-7100: the
echo has ended before the receiver recovers (section 5). It needs a second
receiver, a diplexer and enough isolation, and the received offset then mixes
two references unless the second receiver's is calibrated against the
radio's. Through an inverting transponder the transmitting radio's own error
appears times the sum of the frequencies. The power needed for the station to
see its own signal on an omnidirectional antenna is a link question for
other reviews.

**Route 4, other users.** Receive-only, so within the IC-7100's ability
between transmissions. Other stations' signals carry their own reference
errors and their own tuning habits (fixed uplink, manual tuning, or full
computer tuning `[operator reports: KB5MU, WA4SCA, KO4MA]`), so their absolute
frequency says little; the rate of change says more.

**Across all four.** The cheapest reductions are the ones that turn unknown
constants into known ones: a GPS position, a disciplined clock with PPS or a
well-behaved NTP daemon, a one-time measurement of audio and command latency,
and a reference calibration. The service-manual figure suggests the reference
is set to about ±0.07 ppm at the factory, but nothing found says how well a
given radio holds that over years.

## What this review could not establish

- **IC-7100 behaviour at a frequency step**: receiver mute, phase continuity,
  transmitted transient, time from command to effect. Not in the manuals; no
  measurement found for this or any Icom radio.
- **Cross-band split timing**, and whether the manual states that split VFOs
  may be on different bands.
- **Which firmware version added commands 25 and 26**, and whether a write to
  the unselected VFO is accepted during transmission.
- **Whether CI-V frequency writes are accepted while transmitting**, beyond
  two mailing-list statements.
- **Latency** of the radio's receive DSP, transmit modulator, USB audio path
  and CI-V execution. Only the ARRL turnaround figures constrain them.
- **Frequency accuracy as delivered**, warm-up, transmit-heating and fan
  behaviour of an IC-7100 at 145 and 435 MHz beyond the single on-file figure
  in the oscillator note; the tolerance of the audio codec's crystal; the step
  size of REF Adjust.
- **DDS word lengths** (AD9951, AD9837) from the datasheets, which timed out.
  The granularity figures rest on recalled values.
- **Whether the transmit bandwidth setting applies in data mode**, and the
  properties of the 12 kHz IF output.
- **Operator practice with an IC-7100 on linear transponders.** The 2014
  mailing-list thread was refused; nothing first-hand and detailed was opened.
- **Second-receiver practice**: dongle overload levels, measured isolation
  between 2 m and 70 cm antennas, any write-up of a dongle beside a
  half-duplex transmitter.
- **Antennas other than one Lindenblad**; mast-head preamplifier models, their
  switching and power limits; attenuator practice for very low uplink power.
- **Measured NTP accuracy on consumer links.** Only an abstract and three
  documentation statements, which disagree by two orders of magnitude.
- **RSGB RadCom and Sherwood measurements** of the IC-7100.
- Code readings of Gpredict, flrig and Hamlib's `icom.c` were made through a
  summarising tool. The last 88,000 characters of `icom.c` were not read. The
  full-manual pages came from a third-party transcription with scrambled
  tables; power ranges, baud rates and the stability clause were confirmed
  against Icom's own basic and service manuals, the CI-V table was not.

## Sources

### Icom documentation

- Icom, *IC-7100 Instruction Manual* (basic), A-7085H-1EX, 2013:
  [Icom UK copy][basic]. **Opened**, text extracted.
- Icom, *IC-7100 Service Manual*, 2013: [copy at ok2kld.cz][sm]. **Opened**,
  text extracted (specifications, circuit description, adjustment, parts
  list).
- Icom, *IC-7100 Advanced Instructions* (full manual), ManualsLib
  transcription: [split, p. 113][adv-113]; [connectors, p. 327][adv-327];
  CI-V table [p. 356][adv-356], [357][adv-357], [363][adv-363],
  [364][adv-364], [365][adv-365], [366][adv-366]; specifications
  [p. 371][adv-371], [372][adv-372]. **Second-hand**: ManualsLib's page
  transcription of Icom's manual, opened; tables scrambled.
- Icom America, [IC-9700 product page][icom-9700]. **Opened.**

### Laboratory reports

- W. Silver, N0AX, and ARRL Lab, "Icom IC-7100 HF/VHF/UHF Transceiver", *QST*,
  July 2014, pp. 45–51: [reprint][qst]. **Opened.**
- A. Farson, VA7OJ/AB4OJ, *IC-7100 User Evaluation & Test Report*, issue 3,
  9 September 2014: [PDF][ab4oj]; [index page][ab4oj-main]. **Opened.**

### Component and device documentation

- Texas Instruments, *PCM2901/PCM2903*, SLES034C, 2007: [datasheet][pcm2901].
  **Opened.**
- RTL-SDR Blog, [V3 datasheet][rtlsdr-v3]. **Opened.**
- FUNcube Dongle, [Pro+ description][fcdpp]. **Opened.**
- RigPix transcriptions: [IC-9100][rp-9100], [IC-910H][rp-910h],
  [FT-847][rp-847], [TS-2000][rp-2000]. **Second-hand**: RigPix
  transcriptions of the makers' specifications, opened.

### Software source and documentation

- Hamlib, [`rigs/icom/ic7100.c`][hamlib-7100] and
  [`rigs/icom/icom.c`][hamlib-icom], master branch, read 17 December 2026.
  **Opened** by summary; `icom.c` in part.
- flrig, [`IC7100.cxx`][flrig]. **Opened** by summary.
- wfview, [`rigs/IC-7100.rig`][wfview], file version 2.11. **Opened.**
- Gpredict, [`src/gtk-rig-ctrl.c`][gpredict]. **Opened** by summary.
- E. Eichmann, DK1TB, [SatPC32 FAQ][satpc32-faq]. **Opened.**
- W4ATC, [SatPC32 setup with an IC-9700][w4atc], 2024. **Opened.**
- Hamlib-developer list, ["Setting frequency in split mode using
  hamlib"][hamlib-2011], October 2011. **Opened**; operator report.
- Hamlib issue [1218][hamlib-1218] (ID-5100). **Opened**, not used.

### AMSAT and operator material

- AMSAT, [Station and Operating Hints][amsat-hints], updated 15 February
  2026. **Opened.**
- AMSAT, [Linear Satellite Frequency Summary][amsat-linear], updated
  31 October 2026. **Opened.**
- A. Monteiro, AA2TX, ["A Simple Desense Filter for Mode-J
  Satellites"][desense], undated. **Opened.**
- A. Monteiro, AA2TX, ["A Parasitic Lindenblad Antenna for 70cm"][lindy],
  AMSAT Proceedings 2006. **Opened.**
- P. Williamson, KB5MU, ["The One True Rule for Doppler Tuning"][otr], 1994,
  updated 1999. **Opened.**
- A. Biddle, WA4SCA, [article on full Doppler tuning][fdt], *The AMSAT
  Journal*, July/August 2010, pp. 9–12. **Opened.**
- A. Glasbrenner, KO4MA, ["A Short Introduction to Using Your FT-817 and
  Arrow for SSB Satellite Demonstrations"][ko4ma], *The AMSAT Journal*,
  January/February 2005, p. 8. **Opened** as a scanned page.
- AMSAT-BB: [K. Alexander, VE3HLS, 16 November 2019][bb-2019-11];
  [J. Kludt, 3 September 2019][bb-2019-09]. **Opened**; operator reports.
- Libre Space forum, ["Help needed with IC-7100 and Gpredict
  2.2.1"][libre-2018], April 2018. **Opened**; no technical content.
- AMSAT-DL, [QO-100 NB transponder bandplan and operating
  guidelines][qo100], 19 October 2018, amended 2020. **Opened.**

### Timekeeping and audio

- ntp.org, [NTP FAQ, "How does it work?"][ntpfaq]. **Opened.**
- chrony project, [FAQ][chrony-faq]. **Opened.**
- GPSD project, [GPSD Time Service HOWTO][gpsd-howto]. **Opened.**
- A. N. Novick and M. A. Lombardi, "Practical limitations of NTP time
  transfer", 2015 Joint Conference of the IEEE IFCS and EFTF, pp. 570–574,
  DOI [10.1109/FCS.2015.7138909][novick-doi] (seen in the Crossref record);
  [NIST record][novick-nist]. **Abstract only.**
- Microsoft, [Support boundary for high-accuracy time][ms-boundary] and
  [Windows Time service tools and settings][ms-w32tm], 2026. **Opened.**
- Microsoft, [Low latency audio][ms-audio], 2025. **Opened.**
- systemd, [`timesyncd.conf`][timesyncd]. **Opened.**
- PipeWire, [`pipewire.conf` manual][pipewire]. **Opened.**
- WSJT-X, [User Guide 2.6.1][wsjtx]. **Opened**, first tenth only.

### Repository material

- `_ref/oscillator/Fable-5.2/31-tcxo-transceivers.md` and
  `_ref/oscillator/Fable-5.2/README.md`. **Read.**
- `docs/fast-radio-capacity.md` (transmit bandwidth settings). **Read** in
  part.

### Not opened

- Icom-hosted [full manual][icom-full]: larger than the fetch limit; the
  ManualsLib transcription was used instead.
- Icom firmware release notes for the IC-7100: address not known, search
  unavailable.
- Analog Devices [AD9951 datasheet][ad9951]: timed out twice. AD9837
  datasheet: not tried.
- AMSAT-BB 2014 thread on the IC-7100 and SatPC32
  ([thread][bb-2014]): refused (HTTP 403); a related [message][bb-2014-msg]
  timed out. Known only from a search summary.
- QTH issue ["Hamlib forces VFO B on IC-7100"][qth-117]: HTTP 404. Known only
  from a search summary, as is a Hamlib commit removing MAIN/SUB from
  `ic7100.c`.
- RSGB RadCom review of the IC-7100: not found in one search.
- Sherwood Engineering receiver table: not fetched.
- M2 eggbeater antenna page: HTTP 404 at the address tried. AA2TX's
  [EZ-Lindenblad for 2 metres][ezlindy] and VE4SW's
  [IC-9700 SatPC32 guide][ve4sw]: not fetched.
- Mills's NTP papers and measurement studies of NTP on consumer links: not
  searched.
- WSJT-X guide sections on split operation and Doppler tracking: beyond the
  part of the page read.

## Brief

Research the capabilities and limits of an Icom IC-7100-based station (and
near-equivalent single-radio stations) for computer-controlled operation
through amateur linear-transponder satellites with omnidirectional antennas:
frequency control, duplex limits, frequency stability, timing, audio, station
clock and position accuracy; with full-duplex radios and add-on receivers as
context.

Objective: establish from manuals, laboratory reviews, source code and
operator reports what an IC-7100 can and cannot do for Doppler-compensated
weak-signal work through V/U and U/V linear transponders, and what the
surrounding station (computer clock, audio path, antennas, a possible second
receiver) contributes to frequency and timing error.

Key questions:

- IC-7100 specifications from the full instruction manual: bands, output
  power range on 144 and 430 MHz (maximum and minimum settable), frequency
  stability figure and its conditions, tuning resolution, SSB/data filter
  widths, USB audio codec (sample rate, latency), CI-V over USB (baud rates),
  DATA modes, AGC options, receive sensitivity on 144/430 MHz, duty-cycle
  guidance for continuous-carrier modes.
- Satellite operation: the IC-7100 has no satellite mode and is not full
  duplex. Confirm. Is cross-band split (receive on 435 MHz, transmit on
  145 MHz or the reverse) supported, and how? Which CI-V commands set the
  transmit VFO while receiving (does it support 0x25/0x26 for the unselected
  VFO, or must software swap VFOs)? Can the frequency be changed by CI-V
  while transmitting? What happens to receive audio and to the synthesiser at
  each frequency change (mute, PLL lock time, phase continuity)?
  Transmit/receive turnaround times (the ARRL Lab's QST product review of the
  IC-7100 reports TX–RX and RX–TX turnaround and frequency accuracy; RSGB
  RadCom and Sherwood/other lab measurements too). Hamlib's IC-7100 backend
  and known issues; Gpredict and SatPC32 support and how operators actually
  work satellites with an IC-7100 (operator reports).
- How Icom's synthesiser of this generation makes 1 Hz steps (DDS plus PLL),
  and any published measurement of frequency-step transients or phase
  continuity in Icom radios.
- Frequency accuracy in practice: ±0.5 ppm is ±73 Hz at 145.9 MHz and ±218 Hz
  at 435 MHz; warm-up and transmit-heating drift. The repository already
  holds oscillator research you may read and cite by path:
  `_ref/oscillator/Fable-5.2/31-tcxo-transceivers.md` and its README. Do not
  repeat it; say what it implies at 145 and 435 MHz. Is there any external
  reference input (the IC-7100 has none as far as the coordinator knows; the
  IC-9700 has a 10 MHz input)?
- Half-duplex consequences: the station cannot hear its own downlink while
  transmitting. What second receiver could (RTL-SDR-class dongle, second
  transceiver), and what goes wrong: third harmonic of a 145.8–146 MHz uplink
  falls at 437.4–438 MHz inside the 70 cm satellite downlink band; desense;
  required filtering or a duplexer; separate antennas. Find documented
  practice.
- Full-duplex alternatives for context only: IC-9700 (satellite mode,
  reference input and how well it locks), IC-9100, IC-910H, FT-847, TS-2000,
  paired radios, SDR transceivers; QO-100 station equipment.
- Station timekeeping: achievable accuracy of a computer clock under NTP on
  Linux and Windows defaults (typical and worst case), GPS/PPS; and the
  unknown latency of the USB audio path and CI-V command execution (tens to
  hundreds of milliseconds). A timing error δt becomes a frequency error of
  (Doppler rate)·δt, e.g. 0.1 s at 100–300 Hz/s.
- Station position: GPS versus a Maidenhead locator; antenna height.
- Omni antennas used with single-radio satellite stations (eggbeater,
  turnstile, QFH, Lindenblad, dual-band vertical), typical gain patterns,
  feedline loss and mast-head preamplifier practice with a transceiver that
  also transmits on that feedline (sequencing).
- Minimum power: how far the IC-7100's power can be reduced and how a station
  gets lower (attenuators), since the aim is a very weak uplink.

Suggested sources: the Icom IC-7100 full instruction manual and CI-V
reference, Icom technical reports or service manual, ARRL QST product review
and expanded test report, RSGB RadCom review, Hamlib source
(rigs/icom/ic7100.c), Gpredict and SatPC32 documentation, AMSAT articles and
operator write-ups (marked as operator reports), NTP/chrony literature (e.g.
Mills; measurement studies of NTP accuracy).

Constraints: separate manual statements from measurements and from operator
reports; where the manual is silent (for example on frequency change during
transmit), say so and report what operators or source code show; do not
overstate.

[basic]: https://icomuk.co.uk/files/icom/PDF/productManual/IC-7100_ENG_Paper_0.pdf?pdf=IC-7100-Manual
[sm]: https://ok2haz.ok2kld.cz/ok2haz/wp-content/uploads/2017/01/IC-7100_service_manual.pdf
[adv-113]: https://www.manualslib.com/manual/834640/Icom-Ic-7100.html?page=113
[adv-327]: https://www.manualslib.com/manual/834640/Icom-Ic-7100.html?page=327
[adv-356]: https://www.manualslib.com/manual/834640/Icom-Ic-7100.html?page=356
[adv-357]: https://www.manualslib.com/manual/834640/Icom-Ic-7100.html?page=357
[adv-363]: https://www.manualslib.com/manual/834640/Icom-Ic-7100.html?page=363
[adv-364]: https://www.manualslib.com/manual/834640/Icom-Ic-7100.html?page=364
[adv-365]: https://www.manualslib.com/manual/834640/Icom-Ic-7100.html?page=365
[adv-366]: https://www.manualslib.com/manual/834640/Icom-Ic-7100.html?page=366
[adv-371]: https://www.manualslib.com/manual/834640/Icom-Ic-7100.html?page=371
[adv-372]: https://www.manualslib.com/manual/834640/Icom-Ic-7100.html?page=372
[icom-full]: https://www.icomjapan.com/support/manual/2288/
[icom-9700]: https://www.icomamerica.com/lineup/products/IC-9700/
[qst]: https://www.randl.com/rev/icom/ic7100.pdf
[ab4oj]: https://www.qsl.net/ab4oj/icom/ic7100/7100notes.pdf
[ab4oj-main]: https://www.qsl.net/ab4oj/icom/ic7100/main.html
[pcm2901]: https://www.ti.com/lit/ds/symlink/pcm2901.pdf
[ad9951]: https://www.analog.com/media/en/technical-documentation/data-sheets/AD9951.pdf
[rtlsdr-v3]: https://www.rtl-sdr.com/wp-content/uploads/2018/02/RTL-SDR-Blog-V3-Datasheet.pdf
[fcdpp]: http://www.funcubedongle.com/?page_id=1073
[rp-9100]: https://www.rigpix.com/icom/ic9100.htm
[rp-910h]: https://www.rigpix.com/icom/ic910h.htm
[rp-847]: https://www.rigpix.com/yaesu/ft847.htm
[rp-2000]: https://www.rigpix.com/kenwood/ts2000.htm
[hamlib-7100]: https://raw.githubusercontent.com/Hamlib/Hamlib/master/rigs/icom/ic7100.c
[hamlib-icom]: https://raw.githubusercontent.com/Hamlib/Hamlib/master/rigs/icom/icom.c
[hamlib-2011]: https://sourceforge.net/p/hamlib/mailman/message/28292868
[hamlib-1218]: https://github.com/Hamlib/Hamlib/issues/1218
[flrig]: https://raw.githubusercontent.com/w1hkj/flrig/master/src/rigs/icom/IC7100.cxx
[wfview]: https://gitlab.com/eliggett/wfview/-/raw/master/rigs/IC-7100.rig
[gpredict]: https://raw.githubusercontent.com/csete/gpredict/master/src/gtk-rig-ctrl.c
[satpc32-faq]: http://www.dk1tb.de/FAQ_e.htm
[w4atc]: https://w4atc.ncsu.edu/wp-content/uploads/2025/01/SatPC32_Setup_W4ATC_V3.pdf
[amsat-hints]: https://www.amsat.org/station-and-operating-hints/
[amsat-linear]: https://www.amsat.org/linear-satellite-frequency-summary/
[desense]: https://www.amsat.org/a-simple-desense-filter-for-mode-j-satellites/
[lindy]: http://www.amsat.org/wordpress/wp-content/uploads/2014/01/70ParaLindy.pdf
[ezlindy]: http://www.amsat.org/wordpress/wp-content/uploads/2015/08/An-EZ-Lindenblad-Antenna-for-2-Meters2.pdf
[otr]: https://www.amsat.org/the-one-true-rule-for-doppler-tuning/
[fdt]: http://www.amsat.org/wordpress/wp-content/uploads/2015/02/FDT-WA4SCA.pdf
[ko4ma]: http://www.amsat.org/wordpress/wp-content/uploads/2014/01/FT817-Arrow-SSB_Satellites-200501.pdf
[ve4sw]: https://www.amsat.org/wordpress/wp-content/uploads/2020/01/SatPC32-IC9700-Setup-1.pdf
[bb-2019-11]: https://mail.amsat.org/archives/pipermail/amsat-bb/2019-November/075466.html
[bb-2019-09]: https://mail.amsat.org/archives/pipermail/amsat-bb/2019-September/074755.html
[bb-2014]: https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/thread/B55BDP4I5GBE4CF226YW7PIE5BKGZYXO
[bb-2014-msg]: https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/message/63PJJTYTPEDWEYPXI52BHINWAOGGJ3YZ/
[libre-2018]: https://community.libre.space/t/help-needed-with-ic-7100-and-gpredict-2-2-1/1945
[qth-117]: https://bitbucket.org/wbustraan/qth/issues/117/hamlib-forces-vfo-b-on-ic-7100
[qo100]: https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/
[ntpfaq]: https://www.ntp.org/ntpfaq/ntp-s-algo/
[chrony-faq]: https://chrony-project.org/faq.html
[gpsd-howto]: https://gpsd.gitlab.io/gpsd/gpsd-time-service-howto.html
[novick-doi]: https://doi.org/10.1109/FCS.2015.7138909
[novick-nist]: https://www.nist.gov/publications/practical-limitations-ntp-time-transfer
[ms-boundary]: https://learn.microsoft.com/en-us/windows-server/networking/windows-time-service/support-boundary
[ms-w32tm]: https://learn.microsoft.com/en-us/windows-server/networking/windows-time-service/windows-time-service-tools-and-settings
[ms-audio]: https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/low-latency-audio
[timesyncd]: https://www.freedesktop.org/software/systemd/man/latest/timesyncd.conf.html
[pipewire]: https://docs.pipewire.org/page_man_pipewire_conf_5.html
[wsjtx]: https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.6.1.html
