# Legacy satellite search frequencies

Reviewed 21 December 2026. The [Legacy frequency selector](../../../docs/legacy-frequencies.md#satellite-search-presets)
uses nominal downlink **dials**. A dial, an individual RF tone and a
time-dependent ground receiver setting are three different quantities.
The [compiled table](../../../src/legacy/frequencies.cpp) stores the first
and an initial audio tone of 1500 Hz. The LEO rows prepare tracking on
the Satellite tab. No radio action is needed to browse the table.

## Where the numbers come from

[AMSAT's linear transponder list](https://www.amsat.org/live-linear-satellites/)
gives the nominal passband edges, inversion and operating cautions.
The [operator's 16 January 2022 comment on a December 2021 article](https://klop.solutions/ft4-via-satellite-using-mac-software/)
gives the RS-44, JO-97 and TO-108 FT4 dial pairs below. Luis del Molino,
EA3OG, describes how SatPC32 `Doppler.SQF` digital entries were used for
FT4 in his [LEO operating course, pp. 90–91](https://radioaficion.biz/wp-content/uploads/2025/03/Operacio-amb-satel%C2%B7lits-LEO-en-10-lleconsCAT.pdf#page=91).
The course identifies its list as historical. We used its description of
the convention and independently checked the three pairs against the
operator list and passbands. The AO-73 row applies the same 2 kHz inset
to the published lower downlink edge as a search hypothesis.

| Spacecraft · NORAD | USB downlink passband (MHz) | USB receive dial (MHz) | Paired transmit dial (MHz) | First downlink tone at 1500 Hz (MHz) |
|---|---|---:|---:|---:|
| RS-44 · 44909 | 435.610–435.670 | 435.612000 | 145.993000 LSB | 435.613500 |
| JO-97 · 43803 | 145.855–145.875 | 145.857000 | 435.118000 LSB | 145.858500 |
| AO-73 · 39444 | 145.950–145.970 | 145.952000 | 435.148000 LSB | 145.953500 |
| TO-108 · 44881 | 145.915–145.935 | 145.917000 | 435.288000 LSB | 145.918500 |
| QO-100 NB · 43700 | 10489.500–10490.000 | 10489.540000 | 2400.040000 USB | 10489.541500 |

The four LEO FT8 presets simply search these FT4 windows with the FT8
decoder. [Erica's account](https://ericaslab.dev/post/ft4_on_sats/) reports
one RS-44 FT8 contact and much more FT4 activity. It gives no basis for a
general FT8 traffic rate. [AMSAT-UK's demonstration](https://amsat-uk.org/2021/08/15/guide-to-using-ft4-on-satellites/)
establishes that FT4 has worked through AO-73. Check its operating mode,
thermal shift and schedule. AMSAT reports TO-108 sometimes relaying for
about two seconds and then stopping for five. Under that pattern even
an FT4 transmission spans an interruption. A strong carrier alone cannot
establish an FT decode or continuing relay service. See the
[traffic evidence by spacecraft](automatic-traffic-reports.md).

[AMSAT's FO-29 notice](https://www.amsat.org/ans-081-amsat-news-service-bulletins/)
specifies SSB and CW only for its analog transponder. Historical digital
tests do not establish current permission. There is no FO-29 FT preset.

## Translating a search window to a moving radio dial

Let `D` and `U` denote the nominal dials in Hz, `a` the first audio tone
and `x` a signed downlink adjustment. For an inverting linear transponder,
the matched uplink and downlink RF frequencies add to the sum of their
passband centers. A positive downlink shift therefore needs a negative
uplink shift. At positive receding range rate `v`, take
`q = 1 − v/c`, with both speeds in the same units. The first-order
ground settings for the LEO rows are

\[
  d_{\rm RX} = (D+x+a)q_{\rm RX}-a,\qquad
  d_{\rm TX} = (U-x-a)/q_{\rm TX}+a .
\]

Use the range rate at each station and time of operation. USB puts the
audio above the receive dial. LSB puts it below the transmit dial and
the transponder reverses that sideband. For FM the reference is the
carrier with no audio offset. A non-inverting USB uplink instead uses
`(U+x+a)/q_TX − a`. Round the final dial in the radio's supported units.
This calculation does not remove translator drift, transverter offset,
station oscillator error or a distant caller's independent uplink error.
See [passive measurements](passive-measurements.md) and
[FT4 search](ft4-search.md) for the remaining hypotheses.

The Cedar Park recordings show why an adjustable search is important.

* [RS-44 candidate](rs44-live-reception.md) had reconstructed lowest
  tones at 435,611,508–510 Hz. With the nominal dial these would lie
  about 491 Hz **below** the USB dial after perfect downlink correction.
  A −2000 Hz downlink adjustment would instead put them near 1509 Hz
  audio. Three corrected FT4 calls came from one caller in one pass.
* [JO-97 candidates](jo97-live-reception.md) included a first tone near
  145,856,560 Hz, giving about 1560 Hz audio with the same −2000 Hz
  adjustment. A different pass yielded tones near 145,858,300 through
  145,857,880 Hz, already around 1300–880 Hz with zero adjustment.
  Moving the window down 2 kHz can lose those higher signals.

These are conditional reconstructions from the recorded geometry. They
support trying another dial when the passband is quiet. They do not
establish a common permanent offset, verified FT8 reception, unique
relay identification or the ground power needed for contact.

The [22 December UTC field study](rs44-legacy-field.md#choosing-a-receive-window)
tested a −1700 Hz adjustment to the RS-44 dial. Of 82 tracked FT4
decodes, 79 had a first tone below 1700 Hz in that window. This is
evidence for an initial search position on this relay. It leaves the
nominal dials above intact. The [separate transmit check](rs44-legacy-field.md#the-terrestrial-drive-check)
also distinguishes an RF setting from an observed forward-power indication.

**Current RS-44 exception.** The [22 December morning test](rs44-morning-pass.md#operating-adjustment-in-legacy)
supersedes the RS-44 automatic transmit dial below. With a blank offset,
the receive search stays at 435.610300 MHz and the initial transmit dial
is now 145.992100 MHz LSB-D. Enter −1700 explicitly to reproduce the
older nominal inversion.

**Earlier defaults.** At revision `2894c3cf` the [Legacy panel](../../../src/gui/legacy/satellite_panel.cpp)
uses the following initial FT4 and FT8 dial pairs when **Offset (Hz)**
is blank. These are before Doppler and before adding or subtracting the
first audio tone. An explicit `0` restores the nominal pair in the
first table. A manual trim stays in effect when changing targets.

| Relay | Blank trim | USB-D receive MHz | LSB-D transmit MHz |
|---|---:|---:|---:|
| RS-44 | −1700 Hz | 435.610300 | 145.994700 |
| JO-97 | −1200 Hz | 145.855800 | 435.119200 |
| AO-73 | 0 Hz | 145.952000 | 435.148000 |
| TO-108 | 0 Hz | 145.917000 | 435.288000 |

Do not enter the adjustment twice. Matrix [Listen only](../../../docs/matrix-satellite.md#select-a-relay)
quotes **window centers** and can choose a different window. In the
[later JO-97 attempt](jo97-to108-field.md), the blank-offset value,
zero and −1850 Hz all lacked a confirmed decode. That pass cannot rank
the three choices. Search position, opposite [reply slot](rs44-auto-field.md#choosing-a-reply-slot)
and the remote receiver's filter are independent considerations.

## Microwave and FM references

[DD1US, revision 6, p. 4](https://www.dd1us.de/Downloads/Fullduplex%20operation%20in%20FT8%20and%20FT4%20via%20QO-100%20rev6.pdf#page=4)
describes FT4 and FT8 operation at 10489.540 MHz. The
[AMSAT-DL narrowband plan and guidelines](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/)
map 10489.540–10489.580 MHz to 2400.040–2400.080 MHz with 500 Hz
maximum signal bandwidth. Keep the whole emission in that segment.
The reference is the microwave RF dial before any conversion. A station
using an IC-7100 needs appropriate microwave converters and an independent
receive path. Operators must monitor their own downlink throughout
transmission, remain below beacon level and avoid ordinary unattended
operation. The Legacy preset is reference only.

**Implementation update, 22 December 2026.** That limitation describes
the original preset. [Attended Legacy converter operation](../../../docs/legacy-modem.md#qo-100-with-converters)
now uses the same reference explicitly, outside Auto and scans.
The [per-spacecraft checks](operating-requirements.md#what-a-change-of-elements-can-and-cannot-fix)
also describe manual selection of SO-50's separate timer tone.

| FM voice relay | Nominal receive (MHz) | Nominal transmit (MHz) | Uplink CTCSS |
|---|---:|---:|---:|
| [ISS Columbus repeater](https://www.ariss.org/current-status-of-iss-stations.html) | 437.800 | 145.990 | 67.0 Hz |
| [SO-50](https://www.amsat.org/two-way-satellites/so-50-satellite-information/) | 436.795 | 145.850 | 67.0 Hz |

ARISS can power down radios for spacewalks, vehicle operations and
payload work. SO-50 has a ten-minute timer and a distinct 74.4 Hz,
two-second arming procedure. The normal voice tone is 67.0 Hz. A
tracking program should never key a carrier merely to discover whether
the repeater is active. Use transmit tone encoding for access. Requiring
the same tone to open receive squelch can hide valid downlink audio.
The quiet parking channel's tone squelch serves a separate purpose.

## Direct USB checks in Cedar Park

21 December 2026 UTC. A single IC-7100 with vertical antennas was available
in Cedar Park, Texas. The station may move between several nearby sites.
The calculations used the earlier Cedar Park fix, rounded to 30.5033° N,
97.8011° W here. The [bundled elements](compiled-catalog.md) were about
1.2 days old for the two examples. The tests used the production C++
classes through a local diagnostic entry point. There was no transmission.
The USB checks exercised the driver and receive path rather than a human
operating each GUI toolkit.

The [IC-7100 advanced manual](https://www.icomeurope.com/wp-content/uploads/2019/03/IC-7100_IM_D_Advanced_Part3_20180131.pdf#page=118)
describes the CI-V command families. The
[driver](../../../src/satellite/rig.cpp) uses VFO mode and split readback,
normal modulation from MIC for voice, and DATA modulation from USB for
Legacy playback. It sets tone encoding for FM uplinks separately from the
receive tone squelch used while parked. Control acknowledgments and register
readback do not measure audio routing at the microphone, loudspeaker level,
or radiated power.

| Receive-only check | Result and interpretation |
|---|---|
| Direct USB | Both serial interfaces appeared with user ACLs. The paired USB Audio CODEC returned 384,000 bytes in two seconds at 48 kHz, stereo signed 16-bit. |
| Quiet and voice profiles | The driver verified 440 MHz simplex FM with 254.1 Hz TSQL, an ISS-style split with 67 Hz TX tone, another FM dial pair, an inverting SSB voice pair, a DATA pair and a return to park. Release reported successful restoration. |
| Setup time at 19200 baud | Initial park took 0.57 s, first split FM 1.87 s, repeated forced FM check 1.03 s, SSB transition 1.52 s, DATA 1.18 s and park 1.21 s. These are single examples. The FM setup and restoration allowance became 4 s. Ordinary Doppler updates retain the shorter deadline. |
| DATA preflight | Two small two-dial changes took 0.200 and 0.201 s. Full readbacks took 0.642 and 0.644 s. The final checks took 0.675 s each with authorization forced false before any PTT write. A 750 ms lead could not contain both verification stages here. Legacy allows 2.1 s to open and prepare an attended FT send, and aborts a missed opening. Actual keyed latency and on-air UTC alignment remain unmeasured. |
| Live FO-29 window | The predicted elevation fell from about 21° to 20°. The requested beacon USB-D dial moved from 435.789405 to 435.788988 MHz. CI-V acknowledged tracking. Legacy received 232,968 logical 8 kHz samples (29.12 s). No beacon identification was established. The initial negotiation rejected 8 kHz hardware capture, then found a usable rate. The paired path now requests at least 48 kHz with native conversion to Legacy baseband. |
| RS-44 FT8 tuning rehearsal | With the real satellite below the horizon the panel requested quiet parking. Advancing **only the diagnostic input time** to a predicted pass produced a USB-D receive dial moving from 435.618905 to 435.618862 MHz and a planned LSB-D uplink from 145.990686 to 145.990700 MHz. The radio acknowledged the split and Legacy received 57,988 logical samples using the revised rate selection. This checked device control, not reception of RS-44. |

The tracking checks ran with the Linux offline guard enabled. No raw
recordings from these checks are needed to support a decode claim. The
earlier [RS-44](rs44-live-reception.md) and [JO-97](jo97-live-reception.md)
recordings remain the relevant signal evidence. A keying and drain test
using the [in-memory radio](../../../tests/test_gui_legacy_live.cpp) cannot
establish real microphone PTT timing, frequency stability during an actual
transmission, transponder availability or remote readability.
