# Review: Doppler compensation in practice

17 December 2026 · Scope: how satellite Doppler shift is compensated today in
amateur-radio satellite software and radios, in GNU Radio and network ground
stations, and in professional systems that pre-compensate from ephemeris or
from a downlink reference; the conventions, the accuracy reached, the stepping
artifacts, and the precedents for open-loop and beacon-locked correction.
Method: 30 web searches, then about 85 direct page fetches; 17 PDFs were read
as extracted text. The session-wide search allowance ran out part-way, so the
professional-systems part (sections 8 and 9) rests on fewer sources than
planned; the affected gaps are listed. Source code was read through a fetch
tool that returns extracts, so identifiers and constants are given as reported;
the Gpredict constants were re-checked with a second verbatim request, the
WSJT-X ones were not. Derived numbers come from
`scripts/review-doppler-compensation-practice-residuals.py` (output in
`...residuals.out.txt`): circular orbit, spherical non-rotating Earth, which is
good to a few percent.

## Summary

1. **The convention is settled on paper and mixed on the air.** The "One True
   Rule" (Paul Williamson KB5MU, 1994) asks every station to tune both links so
   that its signal sits at a constant frequency at the satellite
   [documentation]. SatPC32, MacDoppler, Gpredict, SkyRoof and others implement
   it, usually as "full Doppler tuning" [documentation]. The only count found
   is a 2010 listening survey that put its use at about half of stations on
   three satellites [operator report, one author]. Stations that tune by hand
   move only the higher band; their signal then walks through the transponder
   by the lower band's Doppler, 4.5 to 6.9 kHz over a pass and up to 6 to
   52 Hz/s [derived].
2. **CAT correction is a staircase, and the default staircase is coarse.**
   SatPC32 computes once per second and by default sends a new frequency only
   after the higher band's Doppler has moved 70 Hz (SSB/CW) [documentation].
   Operators who want smooth correction set that threshold to 0 and the rate to
   10 per second [documentation]. Gpredict defaults to a 1000 ms cycle; WSJT-X
   updates once per second in whole hertz [documentation]. At 10 updates per
   second the worst step on an overhead pass is still 1.3 to 5.2 Hz at
   145.9 MHz and 4 to 16 Hz at 435.6 MHz [derived].
3. **Published measurements of residual error are scarce and larger than the
   documentation suggests.** One developer guide says the orbit model is
   typically good to a few tens of hertz for LEO given good inputs
   [documentation]. The one published amateur
   measurement found, of the RS-44 beacon at 435 MHz with current elements,
   shows the corrected frequency wandering by about 200 Hz on a 9° pass and
   350 Hz on an 85° pass [measured, one satellite, two passes].
4. **Most ephemeris error behaves as a time shift of the Doppler curve.**
   Daniel Estévez found that a six-day-old element set for a 420 km satellite
   needed a 7.38 s shift, after which only a few hertz remained [modelled, one
   satellite, one pass]. He concluded that elements one or two days old can
   typically be used without a search [operator report, from measured
   differences between successive 2017 element sets of several amateur
   satellites]. A one-second timing error is worth 13 to 52 Hz at
   145.9 MHz and 40 to 156 Hz at 435.6 MHz on an overhead pass [derived].
5. **No ephemeris predicts the frequency offsets that dominate absolute
   error.** Transponder and beacon oscillators sit kilohertz from nominal and
   drift: FO-29 was found 3.6 to 4.2 kHz high and drifting about 0.1 Hz/s
   during one eclipse pass [measured, one satellite, one pass]. Two stations
   with ±0.5 ppm references can disagree by up to 291 Hz on a V/U transponder
   [derived]. Every program therefore has a per-satellite calibration found by
   listening to one's own downlink or the beacon [documentation].
6. **Professional open-loop systems budget about 0.1 ppm and very fresh
   ephemeris.** 3GPP requires a satellite terminal to pre-compensate uplink
   Doppler from its GNSS position and broadcast ephemeris, to within ±0.1 ppm
   of the ideal (±0.2 ppm for narrowband IoT terminals at or below 1 GHz)
   [standard]. That is 15 to 29 Hz at 145.9 MHz [derived]. The ephemeris
   validity timer runs from 5 s to 900 s, not hours or days [standard, read
   from a search excerpt]. The network, not the terminal, handles transponder
   frequency error [standard].
7. **Professional practice avoids frequency steps inside a transmission.**
   CCSDS requires phase continuity during an uplink sweep [standard]. 3GPP
   forbids an IoT terminal to change its Doppler pre-compensation inside a
   repetition period [standard]. WSJT-X sets one mid-period frequency for
   radios that cannot retune while transmitting [documentation].
8. **Closed-loop precedents exist at both ends of the scale.** Iridium
   terminals estimate Doppler from the downlink and are then steered by
   corrections from the satellite [documentation]. QO-100 receivers lock to the
   400 bit/s BPSK beacon to remove LNB drift [documentation]; a GPS-locked
   measurement found the transponder itself about 144 Hz off its published
   frequency [measured, one station].

## 1. Conventions on linear transponders

### 1.1 The rule

Williamson's article appeared in *OSCAR Satellite Report* 284 (1 January 1994),
with author notes added in April and December 1999 [documentation]. Its rule is
to tune transmitter and receiver together so the signal keeps a constant
frequency at the satellite [documentation]. The stated benefits are that all
stations in a contact stay together, contacts do not walk through the passband,
and none drifts off the transponder edge [documentation]. Williamson says this
is practical only under computer control, using the same orbit model that
points the antenna [documentation]. For manual operators he gives a fallback:
turn one knob only, the one on the higher band, because it removes more of the
shift; on a 2 m up / 70 cm down satellite that is the receiver, and on a
70 cm up / 2 m down satellite the transmitter [documentation]. He notes that
stations still drift apart under the fallback [documentation]. His 1999 note
says the rule works only if every station in the contact follows it
[documentation].

Alan Biddle WA4SCA restated the case in the *AMSAT Journal* of July/August
2010 [documentation]. He reports that all major tracking programs by then
supported the rule, generally under the name Full Doppler Tuning (FDT)
[documentation]. He gives peak shifts for circular orbits of ±3.0 kHz at
145.9 MHz and ±9.0 kHz at 436 MHz for 800 km, and ±2.9 and ±8.6 kHz for
1500 km [documentation]. Under manual tuning he puts the scatter of uplinks at
the satellite at a few hundred hertz to a few kilohertz as a contact proceeds
[operator report]. He shows two stations about 600 miles apart applying
opposite-signed corrections for about two minutes around closest approach
[documentation, one pass, 1.2/2.4 GHz]. His footnote says the uplink/downlink
pair must be known to about 25 Hz for natural-sounding SSB, and that the
calibration needs touching up a few times a year for spacecraft ageing and
temperature [operator report].

### 1.2 What programs offer

SatPC32's Mode menu has three settings: correct both links (constant
frequencies at the satellite), correct the uplink only, or correct the downlink
only [documentation]. The manual prefers the first when both stations use
automatic correction, and describes uplink-only as widely used with partners
who tune by hand [documentation, manual version 12.5, 2006]. Biddle notes that
most programs let the operator choose which link is corrected, and that mixing
automatic and manual methods caused confusion in his trials [operator report].
The MacDopplerPRO FAQ of about 2000 listed full Doppler tuning as an option
that defaulted to off [documentation, second-hand through a search excerpt].

WSJT-X carries the same idea for Moon bounce as "Constant frequency on Moon":
each station corrects its own one-way shift, so listeners need no knowledge of
either station's location [documentation]. Section 3 covers it.

### 1.3 Who follows which today

The evidence is thin and dated. Biddle's listening survey of AO-7, FO-29 and
VU-52 found about half of stations using FDT [operator report, one author,
2010]. A 2021 AMSAT-BB thread asks whether to abandon full Doppler correction;
its title shows the question was still open, but the thread could not be opened
here [review inference]. The 2020 *AMSAT Journal* FT4 article tells digital
operators to compensate for Doppler and not to drift [operator report].
AMSAT-DL's QO-100 rules make full-duplex monitoring of one's own downlink
mandatory [documentation, bandplan page of 2018 with a 2020 extension]. No
current count of FDT against manual operation was found.

### 1.4 What a third station sees

A station that removes its own downlink Doppler sees every other signal as it
is at the satellite. The table gives the walk of a sender's signal at the
satellite under each habit [derived; script section D].

| Sender's habit on a 145.9 / 435.6 MHz transponder | Walk over a pass | Peak walk rate |
|---|---|---|
| Full Doppler tuning, both links | none, apart from errors (section 6) | none |
| Tunes the higher band only (the manual rule) | 4.5 to 6.9 kHz | 6 to 52 Hz/s |
| Holds the higher band fixed, tunes the lower | 13 to 21 kHz | 19 to 156 Hz/s |

The ranges span 1500 km at 20° maximum elevation to 500 km overhead [derived].
The third row is what SatPC32's uplink-only setting produces on a 2 m up /
70 cm down satellite [review inference]. A hand-tuned signal also moves in
jumps when the operator retunes, which no model predicts [review inference].

## 2. Amateur tracking software

| Program (source, date) | Computes | Sends to radio | Resolution | Stored calibration |
|---|---|---|---|---|
| SatPC32 12.5 manual (2006); 12.8d guides (2020, 2025) | once per second; ×5 or ×10 selectable | when the higher band's Doppler has moved by the "Interval": default 70 Hz SSB/CW, 600 Hz FM; 0 allowed | not stated | per-satellite frequency pair in `Doppler.SQF` |
| Gpredict `gtk-rig-ctrl.c` (master, 2026) | each cycle, default 1000 ms, settable 10 to 30000 ms | when the target differs by ≥1 Hz (≥10 Hz for FT-817-class toggle radios) | 1 Hz in the command | none found; manual offset per session |
| SkyRoof 1.60 guide (2025) | SDR receive corrected in software; CAT "Delay" default 100 ms | not stated | not stated | per-satellite downlink and uplink manual corrections |
| WSJT-X `astro.cpp`, `mainwindow.cpp` (master, 2026) | once per second | not read (that function was not reached) | whole hertz | none (EME use) |
| SDRangel satellite tracker (readme, 2026) | "Doppler correction period" in seconds | applied to its own channel offset | not stated | none found |

All entries are [documentation].

### 2.1 SatPC32

The manual says real-time calculations run at one-second intervals
[documentation]. The CAT menu's interval is a frequency threshold: the program
retunes when the Doppler on the higher of the two bands has changed by that
amount [documentation]. The manual advises not exceeding 100 Hz for SSB because
the pitch change is audible, and suggests 50 to 80 Hz [documentation]. A 2020
setup guide by Stefan Wagener VE4SW gives the shipped defaults as 70 Hz for
SSB/CW and 600 Hz for FM and packet, and shows how to set both to 0
[documentation, SatPC32 12.8d release of December 2019]. A 2025 club-station
guide says the default update rate of once per second is too slow for CW and
SSB, and selects 10 updates per second and an interval of 0 [documentation,
North Carolina State University club W4ATC]. The 2020 FT4 article says the
×5/×10 speed was then temporary, with saving promised for a later version
[operator report].

`Doppler.SQF` holds one comma-separated line per transponder: name, downlink
and uplink in kHz, the two modes, `NOR` or `REV` for the transponder sense, and
two converter offsets [documentation]. The manual says the shipped frequencies
cannot suit any particular station, and that one's own signal may be inaudible
until they are adjusted [documentation]. Calibration is done once per satellite
on a live pass: transmit on a clear frequency, step the uplink correction (10,
100 or 1000 Hz steps) until one's own downlink has the right pitch, then store
it with "Change/Store Data File" and "Uplink Calibration" [documentation]. The
manual says session corrections are otherwise lost on a satellite change
[documentation]. For a satellite with an outdoor converter (AO-40), the
operator zero-beats the beacon and clicks "Correct Actual Deviation"; the
program then shifts the uplink to match, and the manual expects the first
transmission to land within 500 Hz [documentation].

On timing, the manual asks for a PC clock within one second for SSB, citing
drift up to 60 Hz/s at 70 cm on steep passes, and says elements a few months
old are unusable for SSB [documentation]. The FAQ advises new elements every
one to two weeks and claims a one-second clock error matters more than four
weeks of element age [documentation]. Section 6 sets that claim against
measurements.

### 2.2 Gpredict and Hamlib

Gpredict computes downlink and uplink Doppler from range rate each cycle and
sends whole-hertz frequencies through Hamlib's `rigctld` [documentation]. The
cycle defaults to 1000 ms (`ctrl->delay = 1000`), with a spin-button range of
10 to 30000 ms [documentation]. A frequency is written only when it differs
from the last one by at least 1 Hz [documentation]. After each write the code
waits 5 ms (`WR_DEL`) and reads the frequency back, because the radio may not
land on the requested value [documentation].

What limits the rate in practice is the radio link. With a Yaesu FT-847 each
serial command took about 300 ms and a duplex update needed seven, so the
usable cycle was about 2.5 s [operator report, one station, 2017]. Cutting
Hamlib's write delays brought that to 200 to 300 ms [operator report, one
station, 2022]. A 2025 report found the interval stuck near one second
whatever the cycle setting [operator report, one station]. The FT-847's CAT
protocol resolves only 10 Hz [operator report]. With the Icom IC-9700 in 2019,
each update swapped the two VFOs and the transmit frequency stopped updating
during transmission [operator report]; the fault was closed in May 2020 after
Hamlib 4.0 and a Gpredict change [documentation, issue 181]. One contributor
there still reported the waterfall display stuttering [operator report].

### 2.3 SkyRoof

SkyRoof (Alex Shovkoplyas VE3NEA, first released 2025) tracks Doppler inside
its own SDR receiver and steers a transceiver through a companion CAT program
[documentation]. Its guide says SGP4 is typically good to a few tens of hertz
for LEO if the grid square, the clock (to one second), the SDR's ppm
correction and the elements are right [documentation; no measurement is
shown]. It downloads elements from SatNOGS DB every 24 hours and says weekly
updates are not enough, especially for satellites that manoeuvre
[documentation]. It says most satellite transmitters differ from nominal by up
to a few kilohertz, removed by a one-time manual correction that the program
remembers [documentation]. The 2025 AMSAT symposium paper says the operator
aligns the downlink on the satellite's beacon and the uplink on their own CW
signal, once per satellite [documentation]. The CAT "Delay" setting, default
100 ms, sets how often commands go to the radio [documentation].

Version 1.60 includes an FT4 console. Its "Use XIT" option keeps the transmit
audio tone between 1000 and 2000 Hz and retunes the transmitter instead; the
guide says to leave it on unless the radio cannot change transmit frequency
while transmitting [documentation].

### 2.4 Other programs

MacDoppler's FAQ (undated, fetched for this review) describes unlocking the VFO
pair to trim uplink and downlink independently, with the offsets remembered in
preferences [documentation]. SDRangel's satellite tracker applies Doppler to
the frequency offset of its own channels at a user-set period in seconds
[documentation]. The Look4Sat README says nothing about radio control
[documentation]. The CSN Technologies S.A.T. controller is described by its
manual as a self-contained tracker that tunes a transceiver [documentation,
second-hand through a search excerpt]; its update rate was not found. SDR
Console's LEO satellite tracking was not opened; its QO-100 beacon lock is in
section 9.

## 3. WSJT-X

### 3.1 Doppler modes built for EME

The User Guide lists five methods, selected in the Astronomical Data window
[documentation]. The source computes them as follows [documentation,
`widgets/astro.cpp`]:

| Method | Receive correction | Transmit correction |
|---|---|---|
| Full Doppler to DX Grid | mutual Doppler to the partner | the opposite; partner stays on the nominal frequency |
| Own Echo | own two-way echo Doppler | none |
| Constant frequency on Moon | half the own-echo Doppler | the opposite |
| On DX Echo | mutual Doppler | set so the partner hears it on their own echo |
| Call DX | none | set so own echo lands on the listening frequency |

"Constant frequency on Moon" is the One True Rule with the Moon as the
satellite [review inference]. Bob Atkins KA1GT describes it as a virtual
transmitter on the Moon at the agreed frequency, rarely used at 432 MHz and
below [operator report, 2018 with later notes].

### 3.2 Update interval, resolution and the transmit rule

The Doppler values are integers, so corrections are in whole hertz
[documentation]. `astroUpdate` is called from the once-per-second block of
`guiUpdate` [documentation]. The guide asks for a radio that accepts CAT
changes in 1 Hz steps [documentation]. Its Echo-mode text ties tone spacing to
dial granularity: at least 20 Hz spacing if the dial moves in 10 Hz steps
[documentation]. That is the only documented "safe step" rule found: a step no
larger than half the tone spacing [review inference].

The General-tab option "Allow Tx frequency changes while transmitting" should
be set only if the radio accepts them [documentation]. The guide names radios
known to do so: IC-735, IC-756 Pro II, IC-910H, IC-9700, FT-847, TS-590S/SG,
TS-2000 with later firmware, Flex 1500 and 5000, HPSDR, Anan-10 and -100, and
KX3 [documentation]. The IC-7100 is not on the list, which is introduced as
non-exhaustive [documentation]. For other radios WSJT-X makes a single
transmit adjustment before the period, computed for mid-period
[documentation]. The source does this for the time half-way through the T/R
period [documentation].

The EME community met the same limit earlier. Kasal OK2AQ and Suckling G3WDG
moved the correction into a DDS local oscillator with 1 Hz resolution because
some radios refuse CAT during transmit [documentation, undated, about 2015].
They found a 0.5 s loop normally sufficient and 0.1 s available for echo tests
[operator report]. For radios that cannot retune in transmit they also send one
mid-period frequency and judge the leftover drift unlikely to matter much
[operator report]. They report that WSJT-X's calculations allow frequency
setting to a few hertz at 10 GHz [operator report]; that is about 0.3 parts
per billion and applies to the Moon, whose ephemeris is far better than a TLE
[review inference].

### 3.3 FT4 and FT8 through satellites

WSJT-X has no satellite Doppler function; the guide does not mention
satellites [documentation]. Operators run a tracking program beside it.

**FT4, 2020.** Six operators reported FT4 contacts through RS-44, the XW-2
series and CAS-4A/B, using WSJT-X 2.2.1 with SatPC32 (IC-9700, firmware 1.24)
or FlexSATPC (FlexRadio) [operator report]. They found correction at 100 ms
intervals sufficient, including at closest approach [operator report]. Five
stations logged about 36 contacts in one test pass on 21 June 2020 [operator
report, one pass; the article features RS-44]. They used the minimum practical
power in 3 kHz near the bottom of the passband [operator report]. Their beacon
test is in section 6.

**FT8, 2017.** Estévez simulated WSJT-X decoders against the residual left by a
timing error in the Doppler correction, for an overhead pass of a 420 km
satellite at 436.5 MHz [modelled, one pass, WSJT-X r8021]. FT8 decoded up to a
0.17 s error at −18 dB and 0.26 s at −15 dB; JT9A only to 0.05 to 0.06 s
[modelled]. A 0.2 s error left about 35 Hz at closest approach [modelled]. For
a 500 km orbit the matching residual drift is about 0.3 to 0.5 Hz/s, or 4 to
6.5 Hz across a 12.6 s frame, against FT8's 6.25 Hz tone spacing [derived:
1.97 Hz/s per second of error × 0.17 to 0.26 s]. He then transmitted FT8
through FO-29 from a fixed 145.990 MHz uplink below 1 W on a 40° pass, and
removed the Doppler in post-processing with elements whose epoch was an hour
after the pass [measured, one pass]. WSJT-X decoded 24 of 33 periods at −4 to
−24 dB with no timing correction [measured, one pass]. The FT8 signal was
about as strong as the beacon, and he judged about 5 dB less would probably
have worked [operator report].

**What breaks.** Reported failures are of control, not of decoding: one
operator found SatPC32 returning the transmitter to the downlink frequency
because it cannot see WSJT-X keying the radio [operator report, second-hand
through a search excerpt]. A 2026 decoder-project note observes that tracking
programs publish the current corrected frequency about once a second, and that
at 156 Hz/s a one-second step spans about seven FT4 tones [operator report;
computed by that developer, not measured]. A 2025 Gpredict user needed 100 Hz
steps within a second for FT4 and could not get them from an FT-847 [operator
report].

## 4. GNU Radio and network ground stations

**gr-satellites.** The Doppler Correction block (Estévez, July 2022) reads a
text file with one timestamp (seconds, usually UNIX time) and one Doppler value
in hertz per line [documentation]. It interpolates linearly to each sample and
applies a continuous-phase shift [documentation]. It can take time from
`rx_time` stream tags [documentation]. It was written for deep-space targets
that have no TLE and validated on Voyager 1 recordings [documentation]. The
file can equally be produced from a TLE [operator report].

**gr-satnogs and the SatNOGS client.** The client sends rigctl-style frequency
messages; the flowgraph corrects digitally with an oscillator [documentation,
the first part second-hand through a search excerpt].
In the v1.0 block `doppler_correction_cc`, a third-order polynomial is fitted
to the last seven frequency messages and used to predict a set number of
corrections per second (`corrections_per_sec`), so the signal is corrected
between client updates [documentation]. The current client exposes
`SATNOGS_DOPPLER_CORR_PER_SEC` and notes that station coordinate precision
affects Doppler accuracy [documentation]. Later gr-satnogs versions were not
opened.

**Residual Doppler in SatNOGS data.** Stored waterfalls and audio are already
corrected with the element set saved in the observation's metadata
[documentation]. A correct prediction gives a vertical trace; terrestrial
signals appear as curves [operator report]. No source was found that tabulates
residual slopes across the network. A forum contributor (cgbsat, understood to
be strf's author Cees Bassa) fitted Max Valier Sat's Doppler over five days
(9,240 points at 145.96 MHz) to 19 to 22 Hz RMS, and the fitted orbit differed
from the catalogue elements by about 5 km at epoch [measured, one satellite].
He equates 22 Hz there with about 45 m/s of line-of-sight velocity [derived by
that author].

**strf.** Bassa's toolkit turns SDR recordings into timestamped spectra and
fits Doppler curves to identify satellites or adjust elements [documentation].
Its README asks for an NTP-synchronised clock and gives no accuracy figures
[documentation]. Estévez's tutorial fits a newly deployed CubeSat at 437 MHz:
223 Hz RMS against the catalogue elements, 102 Hz after shifting the mean
anomaly by the equivalent of 4 s [measured, one satellite, one pass]. A
neighbouring object's elements fitted about as well with a 6 s different
closest-approach time, and a wrong candidate gave 1378 Hz [measured]. Newly
deployed objects are the worst case for catalogue elements [review inference].

**gr-leo** is a channel simulator for satellite links, not a correction tool
[documentation, project page only].

## 5. Stepped tuning artifacts

### 5.1 Step size from update rate

A sample-and-hold correction updated every T seconds is wrong by up to the
Doppler rate times T just before each update [derived]. Worst cases on an
overhead pass [derived; script section C]:

| Orbit height | Band | Peak rate | T = 1 s | T = 0.2 s | T = 0.1 s |
|---|---|---|---|---|---|
| 500 km | 145.9 MHz | 52 Hz/s | 52 Hz | 10 Hz | 5.2 Hz |
| 500 km | 435.6 MHz | 156 Hz/s | 156 Hz | 31 Hz | 16 Hz |
| 800 km | 145.9 MHz | 30 Hz/s | 30 Hz | 6.0 Hz | 3.0 Hz |
| 800 km | 435.6 MHz | 90 Hz/s | 90 Hz | 18 Hz | 9.0 Hz |
| 1500 km | 145.9 MHz | 13 Hz/s | 13 Hz | 2.7 Hz | 1.3 Hz |
| 1500 km | 435.6 MHz | 40 Hz/s | 40 Hz | 7.9 Hz | 4.0 Hz |

On a 20° pass the rates are 6 to 22 Hz/s at 145.9 MHz and 19 to 65 Hz/s at
435.6 MHz [derived]. With SatPC32's default 70 Hz threshold the steps are 70 Hz
on the higher band whatever the rate [documentation]; scaled to the lower band
that is about 23 Hz [derived: 70 × 145.9 / 435.6].

### 5.2 What operators report

Only one controlled observation was found. Tony K2MO monitored SatPC32's
transmit correction on a second receiver in November 2020. An interval of 10 Hz
made the CW tone change abruptly; an interval of 0 was smoothest; the ×5/×10
speed made only a slight difference [operator report, one station]. He found
the manual's 50 to 80 Hz acceptable for SSB and too coarse for CW [operator
report]. The FT4 group found 100 ms updates sufficient for FT4, whose tones are
20.8 Hz apart [operator report]. The EME authors found 0.5 s sufficient at
10 GHz with a 1 Hz DDS [operator report].

### 5.3 What happens inside the radio

No manufacturer document or measurement was found describing the synthesizer
transient, any receive mute, or the phase behaviour of an Icom, Yaesu or
Kenwood radio at a CAT frequency step. What exists is indirect:

- Whether a step is accepted during transmit depends on the radio. On
  AMSAT-BB in September 2019, Mark Hammond N8MH said it works on the IC-910,
  IC-9100 and IC-9700 [operator report, second-hand through the reply opened].
  John Kludt said Icom radios allow it and that his IC-910H works with a 20 Hz
  step on SSB [operator report]. The questioner noted that SatPC32's
  documentation names Yaesu radios (FT-817, 818, 857, 991) as not allowing it
  [operator report]. KA1GT says an FT-897 cannot be retuned by CAT in transmit
  [operator report].
- Kludt adds that a friend with an IC-7100 has earned a satellite award with it
  [operator report, second-hand]. That shows the IC-7100 is usable, not that it
  retunes cleanly during transmit [review inference].
- Half-duplex Yaesu radios switch VFOs to set the transmit frequency, which
  mutes receive audio at each update [documentation, SatPC32 FAQ].
- The QST review of the IC-9700 (firmware 1.11) measured 1 Hz or less of drift
  within a 15 s transmission after a 10-minute warm-up, and 2 Hz at 1.2 GHz
  during warm-up, against a GPS-locked counter [measured, one unit]. It
  reports users' concern that a few hertz of drift during transmission had
  stopped narrow digital signals decoding, and that firmware 1.11 improved it
  [operator report]. A transmit-induced drift of a few hertz is thus a known
  failure for the narrowest modes [review inference].

### 5.4 Professional norms on stepping

CCSDS recommends that an Earth station keep RF phase continuity at all times
while sweeping the uplink, so the spacecraft receiver stays in lock [standard,
CCSDS 401.0-B-32, recommendation 2.1.4A]. 3GPP says an NB-IoT or eMTC satellite
terminal shall not change its Doppler pre-compensation during a repetition
period, only in defined gaps or at segment starts; the reference is the Doppler
estimated at the start of the transmission [standard, TS 36.102 v18.14.0,
clauses 6.4A.1 and 6.4B.1]. Both avoid an unmodelled discontinuity inside
something the receiver integrates over [review inference]. The software-radio
tools in section 4 apply the correction per sample with continuous phase and
have no steps [documentation].

## 6. Accuracy achieved in practice

### 6.1 Measurements found

| Source | What was measured | Result |
|---|---|---|
| AMSAT Journal FT4 group, 2020 | RS-44 CW beacon at 435 MHz after SatPC32/FlexSATPC correction, newest elements | corrected frequency deviated up to about 350 Hz (85° pass) and 200 Hz (9° pass) from its value at closest approach [measured, two passes] |
| Estévez, 2017 | FO-29, 40° pass, elements with epoch one hour after the pass, software correction | residual was a linear drift of 85 mHz/s (beacon) and 111 mHz/s (transponded signal), about 100 Hz over the pass, attributed to the satellite's oscillator in eclipse [measured, one pass] |
| Estévez, 2017 | same pass, absolute frequency | beacon about 3.6 kHz and transponded signal about 4.2 kHz above nominal [measured, one pass] |
| cgbsat (Bassa), 2019 | one satellite at 145.96 MHz, five days, fitted orbit | 19 to 22 Hz RMS scatter [measured] |
| Estévez, 2019 | newly deployed CubeSat at 437 MHz, catalogue elements | 223 Hz RMS; 102 Hz after a 4 s shift [measured, one pass] |
| KY7DR, 2017 | XW-2C with two FT-817ND radios | downlink correction changed through the pass; −160 Hz suited mid-pass [operator report, one pass] |

The FT4 authors did not analyse their 200 to 350 Hz figure. A pure timing
error would need about 9 s to produce 350 Hz at RS-44's height [derived:
350 Hz ÷ 40 Hz/s], which is large for current elements; a transponder or
receiver drift is as likely [review inference]. Either way FT4 decoded through
it [operator report].

### 6.2 The time-shift model and element age

Estévez shows that a clock error or an along-track orbit error δ leaves a
residual D(t) − D(t − δ), about −δ times the Doppler rate [modelled]. Most of
the error from old elements is along the orbit, so one δ describes it well
[modelled]. In his example, elements six days and nine hours old for a 420 km
satellite needed δ = 7.38 s; with the newest elements δ was often a few hundred
milliseconds, and across the week before the pass sometimes several seconds
[modelled, one satellite, one pass]. Over all 2017 element sets of several
amateur satellites, the position change between consecutive sets was typically
10⁻³ to 10⁻² m/s and sometimes 10⁻¹ m/s; 10⁻² m/s is 0.11 s of δ per day
[measured, several satellites]. He concludes that elements one or two days old
can typically be used without searching δ [operator report, from that range].
The same δ applies worldwide and holds for hours [modelled].

Peak residual for a given δ on an overhead pass [derived; script section B]:

| δ | 500 km, 145.9 / 435.6 MHz | 800 km | 1500 km | Residual drift, 500 km at 435.6 MHz |
|---|---|---|---|---|
| 0.1 s | 5 / 16 Hz | 3 / 9 Hz | 1.3 / 4 Hz | 0.2 Hz/s |
| 1 s | 52 / 156 Hz | 30 / 90 Hz | 13 / 40 Hz | 2.0 Hz/s |
| 5 s | 262 / 781 Hz | 150 / 448 Hz | 67 / 199 Hz | 9.9 Hz/s |
| 10 s | 522 / 1559 Hz | 300 / 896 Hz | 133 / 397 Hz | 19.6 Hz/s |

Growth with element age, from Estévez's range [derived; script section H]:

| Element quality | δ per day | 500 km: Hz/day at 145.9 / 435.6 | 1500 km: Hz/day at 145.9 / 435.6 |
|---|---|---|---|
| Good (10⁻³ m/s) | 0.011 s | 0.6 / 1.8 | 0.2 / 0.5 |
| Typical upper (10⁻² m/s) | 0.11 s | 5.9 / 18 | 1.6 / 4.8 |
| Poor (10⁻¹ m/s) | 1.1 s | 59 / 177 | 16 / 48 |

This linear scaling understates drag, whose along-track error grows faster than
linearly with age [review inference]. Estévez's 7.38 s at six days is about
ten times the "typical upper" row, on a low, draggy orbit [review inference].

### 6.3 Moderate, severe and worst case

| Case | Conditions | Timing-equivalent error δ | Peak Doppler-prediction residual, 145.9 / 435.6 MHz |
|---|---|---|---|
| Moderate | elements under a day old, clock within 0.1 s, 1500 km, 20° pass | about 0.1 s | under 1 Hz / about 2 Hz [derived] |
| Typical | elements 1 to 2 days, clock within 0.5 s, 800 km overhead | 0.5 to 0.75 s | 15 to 25 Hz / 45 to 70 Hz [derived] |
| Severe | elements several days old on a 500 km orbit, or clock 1 to 2 s off, overhead | 1 to 5 s | 50 to 260 Hz / 150 to 780 Hz [derived] |
| Worst | new launch, manoeuvre, wrong object, or very stale elements, 500 km overhead | 10 s and more | 0.5 kHz / 1.6 kHz and more [derived]; 1.4 kHz RMS seen for a wrong object at 437 MHz [measured, one case] |

These rows cover only the orbit and clock. The following add to them and are
not Doppler:

- **Satellite oscillators.** Offsets of up to a few kilohertz [documentation,
  SkyRoof], 3.6 to 4.2 kHz on FO-29 [measured, one pass], with drift near
  0.1 Hz/s in eclipse [measured, one pass] and seasonal retouching [operator
  report, WA4SCA].
- **Station references.** A reference error ε at both radios shifts one's own
  loop-back on an inverting 145.9/435.6 MHz transponder by ε × 581.5 MHz:
  291 Hz at 0.5 ppm [derived; script section G]. Between two stations the
  worst case is the same 291 Hz with opposite errors [derived]. An FT-817
  without the optional TCXO is far looser [review inference].
- **Light time.** Predicting for "now" instead of emission time is an error of
  range ÷ c, at most 10 ms; near closest approach that is under 0.3 Hz
  [derived].

### 6.4 Disagreement between sources

SatPC32's FAQ says a one-second clock error matters more than four weeks of
element age [documentation]. Estévez's data give 0.3 to 3 s of δ in four weeks
for ordinary elements and far more for low orbits [derived from his measured
range]. The FAQ's statement fits high, low-drag satellites and fails for low
ones [review inference]. SkyRoof's guide, written in 2025, says weekly updates
are not enough [documentation]. Likewise a few tens of hertz [documentation,
SkyRoof] and 200 to 350 Hz [measured, FT4 group] are not directly comparable:
the first describes the orbit model given good inputs, the second a whole
station on one satellite.

## 7. Half-duplex and blind uplink operation

A station that cannot hear its own downlink while transmitting cannot use the
standard uplink calibration. The documented practice is:

- **Calibrate on the downlink instead.** SatPC32's manual says that with the
  FT-817/857/897 the frequency calibration must be done on the downlink,
  because the operator cannot hear their own signal [documentation].
- **Update the transmit frequency only between transmissions.** Gpredict's
  FT-817-class "toggle" mode sets the transmit VFO at most once every 10 s and
  does nothing while PTT is on [documentation]. SatPC32 updates the lower band
  of such radios only about every third update to reduce VFO switching
  [documentation]. An AMSAT advertisement of 2010 lists "virtual" VFO tracking
  for the half-duplex FT-817, FT-857, FT-897, IC-706 and IC-7000
  [documentation].
- **Borrow a second receiver.** KY7DR calibrated with two FT-817ND radios, one
  per link [operator report]. SatPC32 has an option to steer only the downlink
  radio in such a pair [documentation].
- **Hold one frequency through the transmission.** With no retuning in
  transmit, the uplink is wrong by the uplink Doppler rate times the time since
  the last update. Over a 13 s word that is up to 170 to 680 Hz at 145.9 MHz
  near closest approach of an overhead pass, and 80 to 280 Hz on a 20° pass
  [derived: 13 s × the rates in section 5.1].

No source describes a half-duplex station verifying its own uplink frequency
without a second receiver or a helper. The round trip to a LEO satellite is 3
to 20 ms [derived: 2 × 500 to 3000 km ÷ c], so the EME habit of listening for
one's own echo after transmitting is unavailable [review inference].

## 8. Professional precedents for open-loop pre-compensation

### 8.1 3GPP non-terrestrial networks

The architecture specification states the rule: the terminal computes the
service-link Doppler from its position and the satellite ephemeris and
pre-compensates its uplink by itself; it must hold a valid GNSS position, valid
ephemeris and common timing-advance data before connecting, and must not
transmit if any is lost [standard, TS 38.300 v17.17.0, clause 16.14.2.2]. In
connected mode it must keep updating the pre-compensation [standard].
Feeder-link Doppler and transponder frequency error are left to the network
[standard].

Requirements [standard]:

| Terminal type | Frequency error against the ideally pre-compensated carrier | Source |
|---|---|---|
| NR satellite terminal | ±0.1 ppm, averaged over 1 ms | TS 38.101-5 v17.12.0, 6.4.1 |
| eMTC (category M1), short or full-duplex transmissions | ±0.1 ppm over one 0.5 ms slot | TS 36.102 v18.14.0, 6.4A.1 |
| eMTC half-duplex over 64 ms; NB-IoT | ±0.2 ppm at or below 1 GHz, ±0.1 ppm above | TS 36.102, tables 6.4A.1-1 and 6.4B.1-1 |

Conformance is tested with Doppler up to 24 ppm for non-geostationary and
0.93 ppm for geostationary satellites [standard, annexes of both
specifications]. The reference scenario figures of 24 ppm and 0.27 ppm/s at
600 km are attributed to TR 38.821 [standard, second-hand through a tutorial
page]. The script gives 23.1 ppm and 0.29 ppm/s for 600 km on a non-rotating
Earth [derived]. The same tutorial's rate for 1200 km (0.43 ppm/s) contradicts
geometry (0.12 ppm/s [derived]) and is not used.

Scaled to the amateur bands, ±0.1 ppm is ±15 Hz at 145.9 MHz and ±44 Hz at
435.6 MHz; ±0.2 ppm is ±29 Hz and ±87 Hz [derived]. The requirement covers the
terminal's own oscillator as well as its Doppler estimate [review inference].

**Ephemeris age.** The broadcast (SIB19 for NR, SIB31 for NB-IoT) carries the
ephemeris as position and velocity or as orbital elements, an epoch time, and a
validity duration [standard, second-hand through a tutorial page and search
excerpts]. The NR validity duration takes values of 5 to 60 s in 5 s steps,
then 120, 180, 240 or 900 s [standard, TS 38.331, read from a search excerpt of
a 3GPP change request]. The terminal runs a timer from the epoch and must
re-read the broadcast before it expires [standard, same excerpt]. So 3GPP
budgets ephemeris seconds to 15 minutes old, refreshed over the air, against a
tolerance near 0.1 ppm. No 3GPP residual-error budget split between GNSS,
ephemeris and oscillator was opened; TR 38.821 and TR 36.763 were not read.

### 8.2 CCSDS

CCSDS 401.0-B-32 (October 2021) treats Doppler as predictable but leaves a
margin for a sweep. For near-Earth (Category A) missions it notes Earth-to-space
Doppler up to ±80 kHz at 2 GHz and rates below 3 kHz/s, and says the shift can
usually be predicted to better than ±1 kHz [standard, recommendations 2.1.3A
and 2.1.4A]. That is 0.5 ppm at 2 GHz [derived]. It recommends a transmitter
sweep range from ±1 kHz up to ±150 kHz at 2 GHz and sweep rates from 500 Hz/s
to 50 kHz/s, chosen so that sweep plus Doppler rate does not unlock the
spacecraft loop [standard]. Spacecraft receiver rest-frequency uncertainty
(±50 kHz at 2 GHz) is larger than the Doppler prediction error [standard]. The
design is open-loop prediction, a deliberate sweep over the remaining
uncertainty, then a phase-locked loop [review inference]. The Green Book
413.0-G was not opened.

### 8.3 Mobile-satellite terminals

**Iridium.** A subscriber unit first detects the Doppler of the downlink, then
estimates the uplink offset and timing using the beam identity, pre-corrects,
and sends a ranging burst; the satellite measures the time and frequency error
and returns corrections, and maintenance messages keep doing so [documentation,
ICAO technical manual draft v1.1, 2006, read from a mirrored copy]. The unit
compensates up to ±37.5 kHz of uplink Doppler [documentation]. This is
open-loop acquisition followed by closed-loop control [review inference]. An
FCC filing for Iridium NEXT gives ±45 kHz [documentation, second-hand through a
search excerpt].

**Aeronautical satcom.** A 1998 Rockwell patent has the aircraft terminal
measure Doppler on a continuous forward channel of known frequency, scale it by
the ratio of transmit to receive frequency, and apply it with opposite sign to
the uplink; its example turns +1000 Hz measured into −1089 Hz applied
[documentation, patent]. The ground station does not track each aircraft
[documentation]. When the reference disappears the terminal holds or
extrapolates the last correction for 5 to 33 s, set by a 100 Hz error budget
[documentation].

**VSAT.** A Viasat patent (priority 2009) has the terminal derive its own
oscillator errors from the measured downlink carrier and symbol rate and
pre-correct its uplink, while the gateway tracks satellite Doppler and
translation error with a common loop over many terminals' bursts
[documentation, patent].

**Argos and Kinéis.** Argos platforms transmit at 401.650 MHz ± 30 kHz in
messages under one second every 90 to 600 s, and the frequency must be stable
because location is computed from the measured Doppler [documentation]. The
page does not say that platforms pre-compensate; a system that locates by
Doppler could not use pre-compensated uplinks for that purpose [review
inference]. The Kinéis filing was not readable.

**LR-FHSS.** Semtech's application note is reported to give no observable loss
up to 100 Hz/s of drift and about 1.5 dB at 300 Hz/s [documentation,
second-hand through a search summary; the note timed out]. The two arXiv papers
opened confirm only that LR-FHSS is promoted as Doppler-robust and that
estimation frameworks are being compared [documentation, abstracts only].

**Not established.** Nothing was opened for Globalstar, Orbcomm or satellite
AIS. ITU-R Report M.2169 on satellite AIS notes only that colliding messages
arrive with different Doppler shifts, which helps separate them [standard].

## 9. Closed-loop correction from a downlink reference

### 9.1 QO-100 beacon lock

The narrowband transponder carries CW beacons at 10489.500 and 10490.000 MHz
and a 400 bit/s BPSK beacon at 10489.750 MHz, generated on the ground from a
GPS-locked reference [documentation, AMSAT-DL bandplan]. SDR Console's
"Geostationary Beacon" function measures the BPSK beacon's offset from nominal
and compensates the receiver, so an unmodified consumer LNB can be used
[documentation]. It is based on the AO-40 telemetry demodulator design, and
since version 3.0.15 the beacon frequency is selectable [documentation]. PE4WJ's
GNU Radio flowgraphs phase-lock to the same beacon [documentation]. Neither
states a residual accuracy.

What the lock is fighting: a 100 Hz change in an LNB's 25 MHz crystal moves the
received frequency about 39 kHz [operator report, second-hand through a search
excerpt]; users report about 10 kHz for a modified LNB and a few hundred hertz
for a TCXO type [operator report, second-hand]. One user reported no drift with
beacon lock over several years; another saw 2 kHz and then 20 kHz and suspected
hardware [operator report, two users, 2023].

Estévez measured the beacons with everything locked to a GPS-disciplined
oscillator in March 2019. Both sat about 144 Hz above the published
frequencies, which he attributes to the transponder's local oscillator; the
beacon spacing was about 3.9 Hz short of 250 kHz, attributed to the generator's
5.85 Hz frequency resolution [measured, one station]. He notes that locking a
loop to the BPSK beacon removes LNB and SDR drift on receive, but the transmit
side has to be corrected separately; estimating the SDR's error from the
250 kHz spacing should give about 50 Hz on transmit [measured and derived by
that author]. Satellite motion changes the beacon spacing by about 5 ppb peak
to peak [measured, that author]; the same fractional motion on the 10.49 GHz
carrier would be of order 50 Hz [derived, approximate: it applies the spacing
figure to the carrier and ignores the separate uplink path]. A beacon-locked
receiver tracks that motion; a transmitter corrected from it still carries its
own uplink Doppler, 0.23 of its downlink Doppler by the frequency ratio
[derived by that author]. His
earlier study found that elements predict the daily Doppler of this
geostationary satellite well except around station-keeping manoeuvres, which
the catalogue reflected several days late [measured, one satellite, about two
weeks].

### 9.2 The transponder's own beacon on LEO satellites

Three documented uses were found. SatPC32's AO-40 procedure compares the
received beacon with its expected Doppler-corrected frequency and applies the
difference to the uplink [documentation]. SkyRoof uses the beacon to set the
per-satellite downlink correction [documentation]. The FT4 group tracked
RS-44's beacon to test their correction [measured]. Estévez proposes a fourth:
measure δ from the beacon, or from a strong carrier sent through the
transponder, and publish it as a correction to the elements, valid for hours
worldwide [operator report; a proposal, not implemented]. On FO-29 the
beacon and a transponded signal drifted in the ratio 1.306, against 1.335
expected if one oscillator drives both [measured, one pass]. A beacon can
therefore calibrate the transponder's translation only where that common
derivation holds [review inference].

A 2008 paper by Oda, Nakasuka and Fernando corrected a CubeSat's element epoch
from beacon Doppler recorded with amateur equipment [measured, abstract
only].

### 9.3 Other pilot-referenced systems

Iridium and the aeronautical example in section 8.3 both take the uplink
correction from a measured downlink. No source was opened on Inmarsat pilot
AFC, Cospas-Sarsat or FLTSATCOM; the search allowance ended first.

## 10. What a weak-signal M-FSK modem would see

Synthesis for a 145.9 MHz uplink and 435.6 MHz downlink; ranges run from
1500 km at 20° to 500 km overhead. All rows are [derived] or [review inference]
from the sections above.

| Existing method | Offset the receiver must absorb | Drift within a word | Steps |
|---|---|---|---|
| No correction at either end | up to ±9 to ±14 kHz between two stations in the worst geometry (inverting transponder); less on one's own loop-back, where the two shifts partly cancel | up to 19 to 156 Hz/s | none |
| Sender tunes by hand, higher band only; receiver corrects its downlink | ±2.3 to ±3.4 kHz walk plus oscillator offsets | up to 6 to 52 Hz/s, plus operator jumps | none |
| Full Doppler tuning by CAT, SatPC32 defaults | prediction residual (section 6.3) plus kilohertz of uncalibrated oscillator offset | residual drift 0.01 to 2 Hz/s per second of timing error | 70 Hz on the higher band, about 23 Hz on the lower |
| Full Doppler tuning by CAT, interval 0 and 10 per second | same | same | 0.6 to 5 Hz at 145.9 MHz; 2 to 16 Hz at 435.6 MHz |
| Software correction per sample (SDR or audio) | same | same | none |
| Half-duplex, one uplink frequency per word | same, plus up to 30 to 260 Hz (5 s word) or 80 to 680 Hz (13 s word) | uplink Doppler rate, 6 to 52 Hz/s | one per word |

For scale, a drift of 1 Hz/s moves a tone 0.16 Hz within a 160 ms cell and
13 Hz across a 13 s word; 50 Hz/s moves it 8 Hz within one cell [derived;
script section E]. FT8 without a drift search failed when the residual drift
across its frame reached roughly two-thirds to one tone spacing [modelled,
section 3.3].

## Implications for the four compensation routes

These are constraints and options drawn from existing practice, not
recommendations. Existing practice was built for voice, CW and FT4; none of it
was designed for 6.25 Hz tone spacing.

**Route 1, open-loop prediction.** Existing practice supports the shape of the
Doppler curve from elements a day or two old, with a timing-equivalent error
that is small on high satellites and can reach seconds on low ones. It does not
support absolute frequency: satellite oscillator offsets of kilohertz and
station reference errors of up to 0.3 kHz are outside any orbit model. The
professional open-loop precedent (3GPP) reaches 0.1 to 0.2 ppm only with
ephemeris minutes old and leaves transponder error to the network. A design
that relies on route 1 alone would seem to need either a carrier-offset search
of some kilohertz or a separate calibration from routes 2 or 3. A single
timing parameter δ captures most of the prediction error and is common to all
stations, which suggests one searched or shared parameter rather than free
offset and drift. CAT steps cannot be made small enough near closest approach
on low satellites for the narrowest tone spacings; correcting in the audio
path with continuous phase, and retuning the radio only between words, matches
both WSJT-X's fallback and the 3GPP IoT rule. Whether the IC-7100 retunes
cleanly during transmit is not established.

**Route 2, beacon Doppler.** Practice shows two uses: setting a per-satellite
downlink offset, and (proposed, not implemented) measuring δ. The aeronautical
precedent of scaling a measured downlink Doppler to the uplink works only if
the reference frequency is known; an amateur beacon's absolute frequency is
not, so the beacon gives the curve's timing more reliably than its offset.
Beacon and transponder may or may not share an oscillator. A half-duplex
station can use a beacon while not transmitting.

**Route 3, sparing self-ranging.** This is the amateur standard calibration,
done by whistle or CW on a clear frequency, and it is the only documented way
to fix the uplink offset. It needs simultaneous reception of one's own
downlink: full duplex, a second receiver, or a helper. Estévez's proposal to
derive δ from a strong carrier and share it is the closest precedent to
updating the orbit model from such a measurement; no implementation was found.
The 3 to 20 ms round trip rules out listening after transmitting.

**Route 4, other users' signals.** Signals from stations using full Doppler
tuning are stationary at the satellite and could in principle reveal the
receiver's own δ; signals from hand-tuned stations walk by kilohertz and jump.
The share of each is unknown today. No precedent for using third-party signals
as a Doppler reference was found.

## What this review could not establish

- The current share of operators using full Doppler tuning; the only count is
  from 2010.
- Any manufacturer statement or measurement of what an Icom radio's
  synthesizer does at a CAT step (transient, mute, phase), in receive or
  transmit, and specifically whether the IC-7100 accepts and cleanly executes
  frequency changes while transmitting.
- The CAT frequency resolution SatPC32 sends, and its behaviour above 10
  updates per second.
- A controlled measurement of FT8, FT4 or PSK decoding against CAT step size.
  The evidence is one operator's CW observation and working practice at 100 ms.
- A systematic, multi-satellite measurement of residual Doppler after TLE
  correction against element age at 145 and 435 MHz. The figures here are one
  two-pass test, one modelled study and scaling from element-to-element
  differences.
- Residual accuracy of SDR Console's or any other QO-100 beacon lock.
- 3GPP's internal error budget (TR 38.821, TR 36.763), and the validity
  duration values as printed in TS 38.331 and TS 36.331 themselves.
- CCSDS 413.0-G; Globalstar, Orbcomm, Kinéis and satellite-AIS Doppler
  handling; Inmarsat pilot AFC, Cospas-Sarsat and FLTSATCOM. These were not
  reached before the search allowance ended; absence here is not evidence that
  no precedent exists.
- MacDoppler's update rate, the CSN S.A.T. controller's behaviour, SDR
  Console's LEO tracking, Look4Sat's radio output, and current gr-satnogs code.
- Why the RS-44 beacon residual was 200 to 350 Hz.

## Sources

### Conventions

- P. Williamson KB5MU, "The One True Rule for Doppler Tuning", OSCAR Satellite
  Report 284, 1994, notes 1999. <https://www.amsat.org/?p=1084> — **opened**
- A. Biddle WA4SCA, "Bringing the One True Rule of Doppler Tuning into the 21st
  Century", AMSAT Journal, July/August 2010.
  <https://www.amsat.org/wordpress/wp-content/uploads/2015/02/FDT-WA4SCA.pdf>
  — **opened**
- R. Parsons W5RKN, AMSAT-BB, 29 September 2010.
  <https://mail.amsat.org/archives/pipermail/amsat-bb/2010-September/029441.html>
  — **opened**
- AMSAT-DL, QO-100 NB transponder bandplan and operating guidelines.
  <https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/>
  — **opened**

### Amateur software: manuals and source

- E. Eichmann DK1TB, SatPC32 manual, version 12.5, 2006.
  <http://www.dk1tb.de/manual_e.pdf> — **opened**
- SatPC32 FAQ. <http://www.dk1tb.de/FAQ_e.htm> — **opened**
- DK1TB, new satellite data (example `Doppler.SQF` lines).
  <https://www.dk1tb.de/NewSatelliteData> — **opened**
- S. Wagener VE4SW, "SatPC32 (Scope Edition) and IC-9700 Setup Instructions",
  6 January 2020.
  <https://www.amsat.org/wordpress/wp-content/uploads/2020/01/SatPC32-IC9700-Setup-1.pdf>
  — **opened**
- W4ATC, "SatPC32 Setup with IC-9700", V3, uploaded January 2025.
  <https://w4atc.ncsu.edu/wp-content/uploads/2025/01/SatPC32_Setup_W4ATC_V3.pdf>
  — **opened**
- Gpredict, `src/gtk-rig-ctrl.c`, master, fetched 17 December 2026.
  <https://raw.githubusercontent.com/csete/gpredict/master/src/gtk-rig-ctrl.c>
  — **opened** (extracts)
- Gpredict issue 181, IC-9700 Doppler control, 2019 to 2020.
  <https://github.com/csete/gpredict/issues/181> — **opened**
- Hamlib issue 404, 2020. <https://github.com/Hamlib/Hamlib/issues/404> —
  **opened**
- SkyRoof User's Guide, v1.60, 2025.
  <https://ve3nea.github.io/SkyRoof/users_guide/skyroof_users_guide.pdf> —
  **opened**; Doppler tracking page
  <https://ve3nea.github.io/SkyRoof/users_guide/doppler_tracking.html> —
  **opened**
- A. Shovkoplyas VE3NEA, "SkyRoof: An Integrated Satellite Tracking and SDR
  Application", AMSAT symposium paper, 2025.
  <https://www.amsat.org/wordpress/wp-content/uploads/2025/11/SS-43_Shovkoplyas.pdf>
  — **opened**
- MacDoppler FAQ. <https://www.dogparksoftware.com/MacDoppler/MacDopplerFAQ.pdf>
  — **opened**
- SDRangel satellite tracker readme.
  <https://raw.githubusercontent.com/f4exb/sdrangel/master/plugins/feature/satellitetracker/readme.md>
  — **opened**
- Look4Sat README. <https://github.com/rt-bishop/Look4Sat> — **opened**
- WSJT-X User Guide source, `vhf-features.adoc`, master.
  <https://raw.githubusercontent.com/WSJTX/wsjtx/master/doc/user_guide/en/vhf-features.adoc>
  — **opened**
- WSJT-X `widgets/astro.cpp`.
  <https://raw.githubusercontent.com/WSJTX/wsjtx/master/widgets/astro.cpp> —
  **opened** (extracts); `widgets/mainwindow.cpp`
  <https://raw.githubusercontent.com/WSJTX/wsjtx/master/widgets/mainwindow.cpp>
  — **opened** in part (the caller, not `MainWindow::astroUpdate` itself)
- WSJT-X 2.7.0 User Guide. <https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.html>
  — **opened** in part (introduction only)

### Operator and developer reports

- D. Beumer W0DHB et al., "Operating WSJT-X FT4 on Satellites", AMSAT Journal,
  May/June 2020.
  <https://edge.flexradio.com/www/uploads/20200818232601/The-AMSAT-Journal-May-June-2020-FT4.pdf>
  — **opened**
- D. Estévez EA4GPZ, "WSJT-X and linear satellites: part I", 12 August 2017.
  <https://destevez.net/2017/08/wsjt-x-and-linear-satellites-part-i/> —
  **opened**; script <https://gist.github.com/daniestevez/1eeb6270d0fbe7070f761d351573aeb0>
  — **opened**
- D. Estévez, "WSJT-X and linear satellites: part II", 22 October 2017.
  <https://destevez.net/?p=3355> — **opened**
- D. Estévez, "First FT8 test through FO-29", November 2017.
  <https://destevez.net/2017/11/first-ft8-test-through-fo-29/> — **opened**
- D. Estévez, STARcon 2018 slides, 21 April 2018.
  <https://destevez.net/wp-content/uploads/2018/04/starcon2018_d_estevez.pdf>
  — **opened**
- T. (K2MO), AMSAT-BB, 17 November 2020.
  <https://mail.amsat.org/archives/pipermail/amsat-bb/2020-November/080284.html>
  — **opened**
- J. Kludt, AMSAT-BB, 3 September 2019.
  <https://mail.amsat.org/archives/pipermail/amsat-bb/2019-September/074755.html>
  — **opened**
- D. Rush KY7DR and G. Henry KA3HSW, AMSAT-BB, June 2017.
  <https://mail.amsat.org/archives/pipermail/amsat-bb/2017-June/063621.html>
  — **opened**
- Libre Space forum, Gpredict with the FT-847, 2017 to 2025.
  <https://community.libre.space/t/configuring-gpredict-for-use-with-yaesu-ft-847/974>
  — **opened**
- jl1nie/mfsk-core issue 559, 1 October 2026.
  <https://github.com/jl1nie/mfsk-core/issues/559> — **opened**
- M. Kasal OK2AQ and C. Suckling G3WDG, "A New Method for Microwave EME Doppler
  Shift Compensation", undated.
  <https://www.radio.feec.vutbr.cz/esl/files/EME/Doc/A%20New%20Method%20for%20Microwave%20EME%20Doppler%20Shift%20Compensation.pdf>
  — **opened**
- B. Atkins KA1GT, "CFOM". <https://mail.bobatkins.com/radio/CFOM.html> —
  **opened**
- C. Suckling, wsjt-devel, 27 September 2024.
  <https://mail-archive.com/wsjt-devel@lists.sourceforge.net/msg27772.html> —
  **opened**
- QST Product Review, Icom IC-9700, January 2020.
  <https://static.dxengineering.com/global/images/technicalarticles/ico-ic-9700_hj.pdf>
  — **opened**

### GNU Radio and network ground stations

- D. Estévez, "Real-time Doppler correction with GNU Radio", 22 July 2022.
  <https://destevez.net/?p=11908> — **opened**
- gr-satnogs v1.0, `lib/doppler_correction_cc_impl.cc`.
  <https://gitlab.com/librespacefoundation/satnogs/gr-satnogs/-/raw/v1.0/lib/doppler_correction_cc_impl.cc>
  — **opened** (extracts)
- SatNOGS client user guide.
  <https://docs.satnogs.org/projects/satnogs-client/en/stable/userguide.html>
  — **opened**
- Libre Space forum, "Doppler Shift Calculation", 2021 to 2025.
  <https://community.libre.space/t/doppler-shift-calculation/8114> — **opened**
- Libre Space forum, "Observation 1037954", 2019 to 2022.
  <https://community.libre.space/t/observation-1037954-raw-data-needed/4746> —
  **opened**
- C. Bassa, strf. <https://github.com/cbassa/strf> — **opened**
- D. Estévez, "An STRF crash course", 3 January 2019.
  <https://destevez.net/?p=6059> — **opened**
- gr-leo project page. <https://gitlab.com/librespacefoundation/gr-leo> —
  **opened** (project page only)
- Y. Oda, S. Nakasuka, P. Fernando, "A Correction Method of Orbit Elements
  Using Amateur Radio Facilities for Nano-Satellites", Space Technology Japan
  7, 33–36, 2008. DOI 10.2322/stj.7.33.
  <https://www.jstage.jst.go.jp/article/stj/7/0/7_0_33/_article/-char/en> —
  **abstract only**

### Standards

- ETSI TS 138 101-5 V17.12.0 (2025-07), 3GPP TS 38.101-5.
  <https://www.etsi.org/deliver/etsi_ts/138100_138199/13810105/17.12.00_60/ts_13810105v171200p.pdf>
  — **opened**
- ETSI TS 138 300 V17.17.0 (2026-08), 3GPP TS 38.300.
  <https://www.etsi.org/deliver/etsi_ts/138300_138399/138300/17.17.00_60/ts_138300v171700p.pdf>
  — **opened**
- ETSI TS 136 102 V18.14.0 (2026-09), 3GPP TS 36.102.
  <https://www.etsi.org/deliver/etsi_ts/136100_136199/136102/18.14.00_60/ts_136102v181400p.pdf>
  — **opened**
- 3GPP change request R2-2407661 to TS 38.331 (validity duration).
  <https://3gpp.org/ftp/Inbox/Dialogika/specs_and_CRs/38.331/38331_CR4877r1_(Rel-17)_R2-2407661_R17_38.331_Clarification%20on%20Validity%20Duration.docx>
  — **abstract only** (search excerpt)
- ShareTechnote, "NTN frequency compensation" (tutorial; source for the
  TR 38.821 figures). <https://www.sharetechnote.com/html/NTN/NTN_FreqCompensation.html>
  — **opened**; TR 38.821 itself **second-hand** through this page
- X. Lin et al., "Doppler Shift Estimation in 5G New Radio Non-Terrestrial
  Networks", arXiv:2108.07757. <https://arxiv.org/abs/2108.07757> — **abstract
  only**
- CCSDS 401.0-B-32, "Radio Frequency and Modulation Systems, Part 1", October
  2021. <https://ccsds.org/Pubs/401x0b32.pdf> — **opened**
- Report ITU-R M.2169, "Improved satellite detection of AIS", 12/2009.
  <https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-M.2169-2009-PDF-E.pdf> —
  **opened**

### Professional systems

- ICAO Technical Manual for Iridium AMS(R)S, draft v1.1, 19 May 2006 (mirrored
  copy).
  <https://frrl.wordpress.com/wp-content/uploads/2009/02/iridium-technical-specification-version-1-1-ica-ams.pdf>
  — **opened**
- T. Campbell (Rockwell), US 6,008,758, filed 1998.
  <https://patents.google.com/patent/US6008758> — **opened**
- Viasat, US 8,489,018 B2, priority 2009.
  <https://patents.google.com/patent/US8489018B2/en> — **opened**
- Argos, "How Argos works".
  <https://www.argos-system.org/about-argos/how-argos-works/> — **opened**
- J. Farhat et al., arXiv:2506.20858. <https://arxiv.org/abs/2506.20858> —
  **abstract only**
- M. Asad Ullah et al., arXiv:2408.09954. <https://arxiv.org/abs/2408.09954> —
  **abstract only**

### Closed-loop references

- SDR Console, Es'hail-2 page. <https://www.sdr-radio.com/EsHail-2> — **opened**
- SDR-Radio forum, "Beacon lock for QO100", October 2023.
  <https://forum.sdr-radio.com/viewtopic.php?p=10393> — **opened**
- PE4WJ, eshailsat2. <https://github.com/pe4wj/eshailsat2> — **opened**
- DJ0ABR, QO100_Transceiver. <https://github.com/dj0abr/QO100_Transceiver> —
  **opened** (the README only mentions beacon lock)
- D. Estévez, "Measuring QO-100 beacons frequency", 23 March 2019.
  <https://destevez.net/?p=6296> — **opened**
- D. Estévez, "Studying Es'hail 2 Doppler", December 2018.
  <https://destevez.net/?p=5932> — **opened**

### Not opened

- AMSAT-BB threads on the new list archive, including "SatPC32 - Change xmit
  freq while transmitting?" and "Should I abandon full Doppler correction?"
  (HTTP 403). <https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/thread/BZ737EDVG4NKUIJTT7CEEOZNXGJCVG67>
- WSJT-X and AMSAT-UK groups.io topics on FT8 by satellite and the Doppler rule
  (HTTP 402). <https://wsjtx.groups.io/g/main/topic/ft8_via_satellite/90139346>
- Semtech AN1200.64, LR-FHSS system performance (timed out).
  <https://www.mouser.com/pdfDocs/AN1200-64_LR-FHSS_system_performance_V1_2.pdf>
- Kinéis FCC technical annex (document did not load).
  <https://fcc.report/IBFS/SAT-LOI-20191011-00113/1950251.pdf>
- Gpredict user manual 1.3 (HTTP 404 at the address found).
- "Intro to Linear Sats" talk slides (file too large).
  <https://ericaslab.dev/downloads/Intro_to_Linear_Sats_Northstar.pdf>
- OE5VLL write-up on SDR Console beacon synchronisation, MacDopplerPRO FAQ, CSN
  S.A.T. manual, Iridium NEXT FCC statement, an AMSAT-BB report on SatPC32 with
  WSJT-X, and the gr-satnogs rigctl message source: seen only as search
  excerpts.
- 3GPP TR 38.821, TR 36.763, TS 38.331 and TS 36.331; CCSDS 413.0-G: not
  fetched.
- Globalstar, Orbcomm, Inmarsat, Cospas-Sarsat and FLTSATCOM documents: not
  searched before the allowance ended.
- Two further arXiv preprints, one on NB-IoT for non-terrestrial networks and
  one on an LR-FHSS transceiver: seen in search results only; their
  identifiers were not confirmed on arXiv and are therefore not given.

## Brief

Objective: a practitioner-level and literature-backed account of existing
Doppler compensation, detailed enough to judge what residual frequency error,
residual drift and stepping artifacts a weak-signal M-FSK modem would see under
each existing method.

Key questions:

- Conventions on linear transponders: full Doppler tuning so the signal is
  constant at the satellite (the "One True Rule", Paul Williamson KB5MU, AMSAT
  Journal), versus fixing the uplink or the downlink. Who follows which today,
  and what that means for how third-party signals in the passband drift as seen
  by another station.
- Amateur software, from manuals and source code: SatPC32 (update interval and
  Hz thresholds, the Doppler.SQF file and its per-satellite calibration
  offsets, how users calibrate), Gpredict (radio control cycle, resolution,
  known limitations), MacDoppler, SkyRoof (VE3NEA, 2025; SDR-based tracking),
  SDR Console (G4ELI; satellite Doppler and the QO-100 beacon lock that removes
  LNB drift), other QO-100 beacon-lock implementations, SDRangel's satellite
  tracker, Look4Sat, the CSN S.A.T. controller, Hamlib/rigctld. WSJT-X: its
  Doppler-tracking modes built for EME (constant frequency on Moon, own echo,
  full Doppler to DX grid, and so on), its update interval, and how operators
  use WSJT-X FT4/FT8 through satellites (which external program does the
  Doppler, what breaks).
- GNU Radio and network ground stations: gr-satellites' Doppler correction
  block and file format, gr-satnogs and the SatNOGS client's TLE-driven
  correction, gr-leo; residual Doppler visible in SatNOGS waterfalls and what
  it says about TLE error; Cees Bassa's strf.
- Stepped tuning artifacts: CAT frequency updates are steps (1 Hz or 10 Hz
  granularity, a few updates per second at best). What happens in the radio at
  each step (PLL or DDS transient, receive mute, phase discontinuity)? Can the
  transmit frequency be changed while transmitting on Icom radios? What do
  operators and developers report about stepped Doppler correction degrading
  FT8/FT4 or PSK decoding, and what step size is considered safe?
- Accuracy achieved in practice: published or measured residual tuning error
  with fresh elements and an accurate clock (Hz at 145 and 435 MHz), and how it
  degrades with element age.
- Half-duplex and blind uplink operation: how stations that cannot hear their
  own downlink keep the uplink on frequency; calibration practice.
- Professional precedents for open-loop pre-compensation from ephemeris plus
  terminal position: 3GPP NTN (Release 17/18: UE pre-compensation of Doppler
  and timing from GNSS position and broadcast ephemeris, SIB19 validity timers,
  residual frequency error requirements in TS 38.101-5 / 36.102 and TR 38.821 /
  36.763), CCSDS guidance on uplink frequency sweep and Doppler
  pre-compensation, Iridium/Globalstar/Orbcomm/Argos/Kinéis terminals,
  satellite AIS receivers, LoRa and LR-FHSS LEO services. What residual errors
  do they budget, and how old may the ephemeris be?
- Precedents for closed-loop correction from a downlink reference: QO-100
  beacon lock accuracy; pilot- or beacon-referenced AFC on other systems (e.g.
  Inmarsat pilot, SARSAT, FLTSATCOM); the use of the transponder's own beacon
  to calibrate the translation frequency on amateur satellites.

Suggested sources: software manuals and repositories (cite setting names, file
names and source files), AMSAT Journal and symposium proceedings, WSJT-X User
Guide and development list, the 3GPP specifications and reports named above,
CCSDS Blue/Green Books (401.0-B, 413.0-G), papers on NB-IoT NTN
pre-compensation, blogs by known developers (e.g. Daniel Estévez EA4GPZ) marked
as operator or developer reports.

Constraints: distinguish what software documents from what users report; give
versions and dates; do not overstate accuracy claims that rest on one
operator's account.
