# Legacy frequency reference

With **Radio control → Manual**, selecting a row in **Frequencies** leaves
the radio untouched. With **IC-7100 USB** and fixed-dial operation, RF shift
and sideband changes also retune the connected radio. A
satellite row also prepares the [Satellite tab](#satellite-search-presets).
For a dial change alone, use **Dial presets** or type the dial in whole
Hz into **RF shift (Hz)** in the [shared row](gui-contract.md#shared-transceiver-controls)
above the tabs. Enter `0` for audio only.
Shared dial frequencies have one dropdown entry. Use the station list
to load a specific station's radio mode and related settings.

A chat row also sets the modem and audio carrier. WSPR, Time and LowFER rows
leave the chat controls unchanged. The time decoders use the listed audio
frequencies independently of the red chat marker. For USB, RF center equals dial plus audio
frequency. For AM, the dial is the RF carrier and the listed audio frequency
is a demodulated subcarrier or tone. The time monitor decodes WWV/WWVH
100 Hz code, the amplitude codes of WWVB, DCF77, MSF and JJY, the phase
codes of WWVB and DCF77, and the
phase or pulse codes of ALS162, BPC, RBU/RTZ and PCSK225. It also observes
some audible and RF ticks without deriving a calendar time. A time-station
entry does not imply a decoder for every format it transmits. All received
time remains unauthenticated and requires an operator's clock preview.

## Digital chat

The PSK31 entries are common USB dial settings. Operators can use the whole
passband. The 1500 Hz cursor is a convenient starting point and does not
define a single compulsory calling channel. Region 1, 2 and 3 have different
40 m band plans. The 17 m and 15 m conventions also vary. See the
[N1MM operating guide](https://n1mmwp.hamdocs.com/manual-operating/digital-modes/),
[RSGB PSK31 guide](https://rsgb.org/main/get-started-in-amateur-radio/operating-your-new-station/psk31-work-the-world-with-low-power/)
and [ARRL JOTA guide](https://nediv.arrl.org/wp-content/uploads/2024/09/JOTA-Successful-Event-rev-083119a.pdf).
The 17 m example uses 18.097 MHz to avoid the busy FT8 area at 18.100 MHz.

The [Olivia Digital DXers Club](https://oliviadigitalmode.org/) recommends
8/250 as a voluntary calling configuration. Its
[community group](https://groups.io/g/Olivia) and the
[West Mountain Radio guide](https://www.westmountainradio.com/kb_view_topic.php?id=OT183)
describe calling windows. The [VK6YSF table](https://www.vk6ysf.com/olivia_freq.htm)
and [Headwaters club guide](https://harcmt.org/chasing-squirrels/keyboard-modes/)
give specific dial and center examples, including the 160 m regional
alternatives. The 6 m example comes from VK6YSF. The presets use a 1500 Hz audio center and
represent suggested points within those windows. The club's published
windows and individual operators' dial settings can differ by several
hundred hertz. The 32/1000 preset is a suggested wideband listening point
within the published 20 m wideband window. These settings do not define
exclusive allocations or guarantee activity.

Contestia has no single universal calling channel. The
[MixW 4 manual](https://rigexpert.com/wp-content/uploads/2023/02/mixw4_help_en-1.pdf)
describes activity ranges around 7072–7074, 10134–10139 and 14100–14112 kHz.
The selector offers example centers within those ranges using 8/250.
The manual also suggests 8/500 for calling, which is not a current
Data Pump profile. Check for traffic across the whole occupied bandwidth.

## WSPR, FT8 and FT4

The [receive scan](legacy-modem.md#scan-the-ic-7100) uses the same
frequency references as the selector. The QO-100 converter reference
stays out of the direct-radio scan.
**FT4 satellite** refers to satellite rows in the FT4 group. **FT4** and
**FT8** include terrestrial references and can include satellite rows.
Enable only the groups appropriate to the station. **WSPR** is a
receive-only reference, while **Contestia**, **Olivia** and **PSK31** use
the indicated chat profiles. Scanning one radio visits frequencies in
sequence. It can miss a complete transmission while tuned elsewhere,
especially for the long WSPR frames. A reference or a scan does not
authorize transmission or establish satellite identity.

The [WSJT-X 3.0.2 working-frequency list](https://github.com/WSJTX/wsjtx/blob/v3.0.2/models/FrequencyList.cpp)
provides the terrestrial USB dial settings. The
[WSJT-X guide](https://wsjt.sourceforge.io/wsjtx-main_en.html)
notes that conventions can change. FT4 entries marked provisional in
WSJT-X are included as listening suggestions. The 60 m allocations and
the regional entries require checking the local band plan. Some VHF and
higher frequencies lie outside the [IC-7100's nominal range](#time-signals);
the application flags these when selected.

The 160 m FT8 dial is 1.840 MHz USB. WSJT-X 3.0.2 does not list a
160 m FT4 working frequency. The [RSGB FT4 contest guide](https://www.rsgbcc.org/hf/information/ft4_tips_and_hints.pdf#page=2)
recommends 1.843 MHz USB on 160 m and 3.576 MHz on 80 m for its
activity. These are contest references, with no guarantee of activity
outside the event. The normal 80 m FT4 dial remains 3.575 MHz.

At 20 m, for example, the WSPR dial is 14.095600 MHz. The usual 200 Hz
WSPR window is centered 1500 Hz above that dial, at 14.097100 MHz.
WSPR is received by the [wideband monitor](legacy-wspr.md), which scans
the audio passband. Selecting its row preserves the current chat mode.
Full WSPR-2 and WSPR-15 messages take approximately 111 and 885 seconds
respectively, and the decoder can miss weak or overlapping signals.
WSPR has no payload CRC or authentication.

FT8 and FT4 rows also select the corresponding chat mode and set the
audio carrier to 1500 Hz. This cursor denotes the first FSK tone.
The 20 m FT8 dial is 14.074000 MHz and the FT4 dial is 14.080000 MHz.
The eight FT8 **DXpedition** entries are separate listening references.
An expedition may announce a different dial. Selecting a reference uses
the ordinary FT8 decoder with its [existing message format limits](legacy-modem.md).
Tune the physical radio to the displayed USB dial and listen across
the passband.

### Satellite search presets

In **Frequencies**, select the satellite's **FT4** or **FT8** row to set
the modem and 1500 Hz first tone. This also selects the target
for **Satellite**. Open that tab to use radio
tracking. Check the station coordinates and pass display. These are the
catalog references before automatic search placement, calibration and Doppler.

Legacy and Matrix, plus Fast when **Force WideIF** is selected while following
Legacy satellite tracking, share one
[IC-7100 acquisition table](../include/datapump/satellite/if_acquisition.hpp).
It defines the initial center displacement, search radius and allowance for
the occupied signal. The [measured IF response and per-relay ranges](matrix-satellite.md#automatic-matrix-reception)
describe how the radio dial is placed. Uncertain predictions can expand the
radius to 6 kHz. A known receive correction centers acquisition on the
corrected frequency. Onboard references use the same satellite radius
without the relay's displacement.

With either [Fixed RX](gui-contract.md#shared-transceiver-controls) setting,
Legacy uses the 12 kHz USB IF for eligible controlled Morse/data, FT4/FT8, beacon
and prediction surveys, including receive-only presets and satellite FT
scans from World Map PNT. The host must provide 48 kHz audio usable
through 19.5 kHz. In this configuration the radio shows FM FIL1 for RX.
The displayed USB dial is the virtual lower edge of the selected audio
channel. The physical VFO appears separately in the satellite status.
The radio's **transmit** DATA sideband, audio cursor, channel pairing and
power rules are independent of this receive adjustment. Legacy voice uses
ordinary audio. Matrix Console uses WideIF when it follows Legacy satellite
digital tracking under either Fixed RX setting. In [Fast satellite reception](fast-mode.md#fast-satellite-reception),
**Auto** selects ordinary SSB audio and **Force WideIF** selects the 12 kHz
input. The full tuner remains available in both modes and shades Fast's
wide search range only during active IF acquisition.
The operator still keys the borrowed split. The blue receive-only regions
outside the paired interval have no uplink.

Each FT browser searches audio up to 3900 Hz. The wide receiver overlaps
adjacent channels so their 400–3400 Hz interiors cover the search interval.
When monitoring a direct reference for prediction maintenance, the
narrower numeric detectors also look halfway between those channels.
Their 1500 Hz spacing covers the 700–2300 Hz center-detector range.
Only the primary channel supplies the waterfall.

Passive beacon and prediction monitoring reconstructs the held dial at
the capture timestamp. Each detector removes the Doppler motion once.
Its channel offset gets added to the dial for RF measurements, leaving
the local audio pitch available for spur and filter checks. Simultaneous
overlapping observations of one peak count once. A discontinuity in the
USB stream starts a new observation. Existing motion, source and orbit
validation still apply. With ordinary SSB audio, filter placement and
roll-off can attenuate signals near an edge.

| Satellite | Nominal downlink USB dial (MHz) | Use |
|---|---:|---|
| RS-44 | 435.612000 | FT4 search, occasional FT8 reported |
| JO-97 | 145.857000 | FT4 search |
| AO-73 | 145.952000 | Check transponder schedule and drift |
| TO-108 | 145.917000 | Intermittent relay, a complete frame may be impossible |
| QO-100 NB | 10489.540000 | [Configure converters](legacy-modem.md#qo-100-with-converters) and independent return monitoring for attended use |
| AO-7 A | 29.448000 | Receive-only suggested passband search |
| AO-7 B | 145.948000 | Receive-only suggested passband search |
| FO-29 | 435.848000 | Receive-only suggested passband search |

The FT8 rows search the same windows as FT4. RS-44, JO-97 and TO-108
use reported operator dials; AO-73 is a passband-based suggestion.
The AO-7 and FO-29 rows are unconfirmed receive-only search suggestions.
AO-7 A and B share a NORAD identifier but use different passbands.
AMSAT's [2020 trials](https://www.amsat.se/2020/05/31/ft4-via-satellite/)
avoided both AO-7 and FO-29 because of power sensitivity.
[AMSAT's FO-29 notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/)
specifies SSB and CW only. Do not transmit FT4 or FT8 on FO-29. AO-7's
power-sensitive operation warrants checking current guidance and using
courtesy; the search rows themselves offer no evidence of a usable FT link.
A preset implies neither a dedicated channel nor
permission to transmit. See the [search-window evidence](../_ref/satellite/Astra-6.3/legacy-extra-search-windows.md).

Leave **Offset (Hz)** blank on Satellite to follow the automatic search
window. The unfocused field shows **Auto**. For FT4 and FT8 this moves
the RS-44 dial to 435.610300 MHz
(−1700 Hz) and JO-97 to 145.855800 MHz (−1200 Hz), before Doppler.
RS-44's automatic relay RX reference starts at −2600 Hz for voice,
Morse and other data. Its FT receive window is 900 Hz above that reference.
Controlled Beacon tracking searches the displaced and nominal windows
separately. Other relay defaults use zero apart from the JO-97 FT window.
On RS-44, 79 of 82 first tones in
[one tracked pass](../_ref/satellite/Astra-6.3/rs44-legacy-field.md)
would have been below the nominal dial. The JO-97 choice places the
[earlier low tone](../_ref/satellite/Astra-6.3/jo97-live-reception.md)
near 760 Hz and higher examples around 2.1–2.5 kHz. These are search
windows. They can miss activity elsewhere in the passband.

**Reading the FT marker.** The shared bar shows the nominal first tone
at the preferred search placement. Select **FT4 search** or **FT8 search**
in Legacy, or click the marker, to return to that placement. A click
keeps FT8 when selected and otherwise chooses FT4. With 1500 Hz audio
and the initial automatic RX reference the two adjusted presets are

| Relay | Placement from catalog | Marker DL (MHz) | Offset from DL center | Paired UL (MHz) | Nominal USB dial (MHz) | Virtual RX dial before Doppler (MHz) |
|---|---:|---:|---:|---:|---:|---:|
| RS-44 | +900 Hz | 435.614400 | −25600 Hz | 145.990600 | 435.612900 | 435.610300 |
| JO-97 | −1200 Hz | 145.857300 | −7700 Hz | 435.117700 | 145.855800 | 145.855800 |

The other FT presets use zero placement adjustment. On RS-44, subtract
1500 Hz from the marker for the nominal USB dial. The initial −2600 Hz
RX reference then gives the pre-Doppler virtual dial. A new receiver
calibration changes the receive tuning and leaves the marker and paired UL
alone. The [search bands](matrix-satellite.md#satellite-tuning-bar) use
the nominal dial. An exact offset entered in **Satellite Tuning** still
uses the downlink center as its origin.

On RS-44 the blank FT setting also uses **145.992100 MHz LSB-D** on
transmit, 900 Hz below the nominal TX dial. This places the returned tone
near the selected audio cursor on the [tested station](../_ref/satellite/Astra-6.3/rs44-morning-pass.md#operating-adjustment-in-legacy).
For example, 790 Hz audio targets 145.991310 MHz at the relay. Check the
displayed split. Receiver and relay offsets can differ between stations
and passes. The adjustment applies only to Legacy Satellite.

Enter **0** in **Offset (Hz)** with RX trim on Auto and TX trim at zero,
then click **Apply** for the catalog pairing.
A signed number
overrides the automatic offset even if the target changes. Explicitly
recalling an FT search restores Auto. For example,
−2000 places the first 1500 Hz tone near 435.611500 MHz on RS-44 before
Doppler. Clearing the box and applying restores automatic selection.
With a numeric offset the matching uplink moves in the opposite direction
on an inverting relay, without the automatic RS-44 translation correction.

**Setup → Trim for** stores corrections separately for each LEO mode
on this panel. **RX trim Hz** replaces the automatic relay reference.
With a numeric Offset it adds to that channel instead. **TX trim Hz**
adds to the linear uplink with either automatic or numeric Offset.
These corrections apply across modulations. A scan uses only the receive
correction. Clear TX trim or enter zero to remove it. An adjustment that
puts the uplink first tone outside the relay leaves reception available.
For JO-97 with blank Offset and zero trim, the reference pair is 145.855800 MHz
USB-D and 435.119200 MHz LSB-D. At a 1552 Hz cursor the two first-tone
targets are 145.857352 and 435.117648 MHz, respectively. For a live FT
burst Legacy can move the physical TX dial and compensate in audio to
keep this target fixed through the pass. See the
[JO-97 uplink examples](../_ref/satellite/Astra-6.3/jo97-uplink.md).

QO-100 requires simultaneous monitoring of one's own downlink and a
signal below beacon level. A single half-duplex radio cannot provide this.
See the [evidence, paired uplinks and FM repeater notes](../_ref/satellite/Astra-6.3/legacy-satellite-presets.md).

## Time signals

**World Map PNT → Time signal** and **Frequencies → Time** use the same catalog.
Select a named entry to enable broadcast time decoding for the chosen
service or, at 60 kHz, the three services sharing that preset.
**Current dial** turns these decoders off without changing the dial.
Manual dial or sideband edits also clear the selection. Even entering
the exact same dial frequency manually leaves time decoding off. The
ordinary text and FT receivers keep using the same capture. A separate
[FT8 timing cue](legacy-clock.md) can still come from live FT8 decodes.
No time server or network lookup is involved.

In **Developer mode**, select **ATS Mini V4 (unsupported)** and use
the [WWV guide](legacy-clock.md#ats-mini-v4-wwv-guide)
to confirm each physical USB dial manually. The time selector leaves out
dials below 150 kHz. The general frequencies catalog is shared across radios.

With IC-7100 USB control, time presets request receive-only AM or USB-D
and borrow **AGC SLOW**. The radio retains its programmed time constants.
The controller checks the settings, opens the USB audio squelch gate, takes
demodulated AF and disables blanking, noise reduction and notches. It restores
borrowed settings on normal release. A USB-D chat profile can keep using the
filter settings after releasing the time receiver's AGC selection. These
settings were tested with a simulated radio. The [IC-7100 reception
survey](legacy-time-survey.md) covers all 29 distinct time dial and mode
combinations and records the limitations of short observations. See the [CI-V command table](https://www.manualowl.com/m/Icom/IC-7100/Manual/366347?page=361)
and [AGC speed settings](https://www.manualowl.com/m/Icom/IC-7100/Manual/366347?page=98).

The [BIPM 2025 time-signals survey](https://webtai.bipm.org/ftp/pub/tai/annual-reports/bipm-annual-report/TIMESIGNALS/timesignals_2025.pdf)
uses information received in February and March 2026. It is a survey of
services and schedules at that time, not a live status feed. The reference
includes services which have since changed or may be off air. The
[NIST WWV](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv),
[NIST WWVB](https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwvb),
[PTB DCF77](https://publica.ptb.de/resources/show/28057),
[NPL MSF](https://www.npl.co.uk/products-services/time-frequency/msf-radio-time-signal)
and [NICT JJY](https://www.nict.go.jp/en/sts/jjy_signal.html) pages describe
their respective services.

* WWV and WWVH share 2.5, 5, 10 and 15 MHz. WWV also lists 20 and 25 MHz.
  Each has AM and USB choices. Use the USB choice to move the 100 Hz
  modulation to 900 and 1100 Hz if the radio attenuates low audio.
  HLA shares 5 MHz. Its [IRIG-H candidate](legacy-wwv.md#hla-frequency-reference)
  can provide a day of year and time without an unambiguous UTC calendar.
* WWVB, MSF and JJY share 60 kHz. JJY also uses 40 kHz. DCF77 uses
  77.5 kHz. The suggested USB dial is 1000 Hz below the RF carrier to
  produce a 1000 Hz audio beat. The [LF receivers](legacy-lf-time.md)
  try amplitude codes and, on the relevant presets, independent WWVB and
  DCF77 phase codes. Check the radio filter and antenna.
* ALS162 (162 kHz) uses phase modulation for French civil time. BPC
  (68.5 kHz) uses phase and pulse widths for Chinese local time. RBU
  (200/3 kHz) and RTZ (50 kHz) use DXXXW pulses. PCSK225 (225 kHz)
  uses phase modulation and a coded frame. Their respective native
  calendar decoders use the 1000 Hz USB beat. Preserve the modulation
  sidebands, especially the 312.5 Hz sidebands for RBU/RTZ. An ordinary
  AM envelope does not preserve carrier phase.
* BPL at 100 kHz has an experimental Loran/Eurofix receiver. It looks for
  nine-pulse groups at 60 ms intervals. The six modulated pulses convey
  early, prompt or late positions. A 1 µs shift at 100 kHz corresponds
  to 36° of phase, potentially observable after frequency translation.
  The receiver checks the symbol alphabet, all 20 Reed–Solomon syndromes,
  and CRC-14 before interpreting candidate type I date/time and type II
  fractional time. It does no error correction. See [ITU-R TF.2487 §7.2,
  tables 17–19](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-TF.2487-2021-PDF-E.pdf#page=66)
  and [M.589-3 Annex 2](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.589-3-200108-I%21%21PDF-E.pdf).
  The subtype assignments are tentative. The deviation field follows
  table 18's nine bits where the prose says ten. Synthetic PCM checks
  cover both subtypes and shifted group boundaries. Real SSB filtering
  may blur adjacent pulses, and the over-air packing and time reference
  edge have no independent confirmation. These reports cannot set a clock.
* BPM (2.5, 5, 10 and 15 MHz), LOL (10 and 15 MHz), RWM (4996, 9996 and
  14996 kHz) and the scheduled RAB/RJH services carry various time
  announcements or second/minute markers. The tick detector observes
  1000, 1200 and 1800 Hz audio pulses and corroborated 1500 Hz hour
  markers. It reports repetition and approximate duration without
  identifying a transmitter. A marker alone cannot supply a UTC calendar
  date. BPM alternates UTC and UT1 periods and must not be
  treated as continuously transmitting UTC. RWM uses keyed RF pulses
  and DUT1 indications. The suggested USB dial places the carrier at
  1000 Hz for observing its ticks. The [tick receiver](legacy-ticks.md)
  checks RWM-like DUT1/dUT1 patterns, LOL and HLA correction candidates,
  and 40 Hz RAB/RJH-like acquisition bursts. The BIPM lists RAB/RJH at
  20.5–25.5 kHz, below the IC-7100's nominal receive range. These
  frequencies require a suitable external receiver or frequency converter.
* MIKES is 25 MHz (the BIPM table is in kHz). It uses DCF77-like
  amplitude coding in UTC with an additional 1 kHz modulation.
  Select **MIKES 25 MHz AM** for the keyed beeps or **MIKES 25 MHz USB**
  for a carrier beat at 1000 Hz. This choice controls calendar interpretation.
  DCF77 uses German civil time. Confusing the two can introduce a one- or
  two-hour error. Changing the dial or sideband clears the selection.
* Canada's CHU formerly broadcast on 3330, 7850 and 14670 kHz.
  [NRC discontinued its shortwave time service on 22 June 2026](https://nrc.canada.ca/en/certifications-evaluations-standards/canadas-official-time/nrc-shortwave-station-broadcasts-chu).
  CHU is absent from the active list.

The [Icom IC-7100 specifications](https://www.icomjapan.com/lineup/products/IC-7100USA/?open=2)
give a nominal 0.030–199.999 MHz and 400–470 MHz receiver range, with
some bands not guaranteed. This is not a guarantee of sensitivity at LF.
The direct controller declines Time presets below 30 kHz before requesting
a retune. With an external VLF receiver or converter, choose manual radio
control, select the preset and arrange the expected audio beat externally.
USB audio must pass the beat frequency and its modulation. AM time codes
at 100 Hz may be attenuated by the radio's audio filtering. A radio
frequency setting alone cannot restore filtered-out components.

## LowFER

US LowFER operation uses the 160–190 kHz band under
[47 CFR 15.217](https://www.law.cornell.edu/cfr/text/47/15.217).
The [LWCA message board](https://lwca.net/mb/index.html) reports activity
around 185.3 kHz. [SIW's operator](https://lwca.net/mb/msg/13704.htm)
has also reported WSPR-15 and Opera-32 at 185.185 kHz. Both presets
place the respective RF center at 1500 Hz in USB.
It is an observed activity area, not a reserved channel. Other countries
and amateur LF/MF bands have different allocations. Listen across the
passband and check local rules before transmitting.
