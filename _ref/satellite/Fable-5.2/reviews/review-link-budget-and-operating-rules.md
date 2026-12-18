# Review: link budget, transponder power sharing, weak-signal digital practice, operating guidelines and rules for very-low-power narrowband signals through amateur linear transponders

17 December 2026 · Scope: what carrier-to-noise-density (C/N0) an
omnidirectional, low-power station can expect through each class of amateur
linear (SSB/CW) transponder; how a transponder treats a weak signal when strong
users are present; what earlier weak-signal digital use has shown; and which
operating guidelines and regulations bear on a paging-like, low-duty, low-power
service. · Method: 29 web searches (the session's shared search budget then
ran out, which is why several threads below end in "not found") and about 85
page fetches, of which roughly 60 returned content; nine PDFs were converted
to text and read (AMSAT Journal FT4 article, AMSAT-DL QO-100 presentation,
XW-3 manual, AMSAT/IARU link model, QEX FT4/FT8 paper, WSJT-X 2.7.0 guide,
IARU Region 1 VHF Handbook 10.03, 88 FR 85126, the 2002 PSK-31 transponder
design notes). Regulation text was read
through Cornell LII's copy of 47 CFR Part 97 because eCFR refused automated
access. Arithmetic is in
`scripts/review-link-budget-and-operating-rules-linkbudget.py` with output in
`...-linkbudget.out.txt` (standard-library Python, `python3 -I`); section
numbers such as "script §7" refer to that output.

This review describes sources. It is not legal advice, and where it reads a
rule against the project's intended use that reading is labelled
`[review inference]`.

## Summary of the most important findings

1. **An omni station is normally downlink-limited.** With a 0 dBic antenna the
   transponder's own noise pedestal arrives between about 0 dB and 22 dB
   *below* the ground receiver's noise in the scenarios computed (script §7),
   so the downlink leg sets the C/N0 and every decibel of on-board gain
   reduction is lost in full `[derived]`. Only a strong satellite near closest
   approach, received with a mast-head preamplifier and under the more
   favourable of the assumed transponder gains, brings the pedestal up to the
   receiver noise `[derived]`.
2. **Full-power reference figures at an omni** (moderate: 2000 km, preamp;
   severe: 3000–4000 km, no preamp or noisy site): RS-44 with 1 W of its 5 W
   assigned to the signal, 48.6 and 35.9 dB-Hz; AO-7 Mode B at its documented
   3 W drive point, 59.8 and 44.6 dB-Hz; FO-29 at beacon level (0.1 W), 38.6
   and 25.9 dB-Hz; a 300 mW FUNcube-class transponder with 0.1 W assigned,
   45.1 and 32.9 dB-Hz; a 100 mW CAS/XW-class transponder with 30 mW assigned,
   33.3 and 22.6 dB-Hz `[derived]` (script §5b). Signals 10, 20 and 30 dB
   weaker are those figures less 10, 20 and 30 dB. Antenna nulls, spin and
   polarisation fades are not in these numbers and can remove a further 10 to
   20 dB for seconds at a time `[review inference]`.
3. **Milliwatts, not watts, reach the pedestal.** The uplink EIRP whose power
   equals the transponder's own noise in 2.4 kHz is about 3–150 mW on a 145 MHz
   uplink and 17–670 mW on a 435 MHz uplink over 1000–4000 km, for assumed
   satellite receiver temperatures of 1000–3000 K and 600–1500 K
   `[derived]` (script §6). A 5 W transmitter on a 0 dBi omni (3.5 W EIRP
   after 1.5 dB of feed loss) is therefore about 14–31 dB above the pedestal
   in an SSB bandwidth on a 145 MHz uplink and 7–23 dB on a 435 MHz uplink
   `[derived]`. The only satellite with a documented sensitivity is AO-7; the
   figures on its page imply a Mode B gain of 146 dB `[derived]`.
4. **"Not noticeable" and "receivable on an omni" pull against each other.**
   The WSJT-X guide puts the audible limit near −15 dB and the waterfall
   visibility limit near −26 dB in 2500 Hz `[documentation]`. A signal held at
   −15 dB relative to the pedestal reaches an omni station at roughly 16 dB-Hz
   when the pedestal equals the receiver noise, 8 dB-Hz when it is 10 dB
   below, and under 3 dB-Hz at 16 dB below `[derived]` (script §11). The
   documented FT8 and WSPR thresholds convert to 13 and 3 dB-Hz `[derived]`.
5. **Power sharing is measured in one place only.** On QO-100's wideband
   transponder the beacon lost 3.45 dB of downlink and the noise floor 1.5 dB
   when other stations loaded the transponder `[measured]` (one transponder,
   about three weeks of recordings). For the LEO transponders the sources are
   qualitative operator accounts. No AGC time constant for any amateur linear
   transponder was found.
6. **Two satellites are effectively closed to this use by their operators'
   terms.** FO-29's Japanese licence lists only A1A and J3E on the transponder
   downlink, and AMSAT's bulletin of 22 March 2026 says FT8, FT4, PSK31 and
   Olivia are not permitted through it `[documentation]`. QO-100's guidelines
   permit unmanned or automatic stations only for humanitarian disaster
   communication with prior permission, and require full duplex
   `[documentation]`; QO-100 is also below the horizon from the contiguous
   United States `[derived]`, and scaling one station's measured beacon level
   puts a beacon-level signal at only about 12 dB-Hz on a 0 dBi antenna
   `[derived]`.
7. **Existing practice is FT4 at well under a watt.** Five operators completed
   about 36 FT4 contacts in one RS-44 pass on 21 June 2020, with computer
   Doppler correction updated every 100–200 ms and one station running about
   0.5 W behind 3 dB of cable `[operator report]`. Their measured residual
   drift of the Doppler-corrected RS-44 beacon was 200–350 Hz over a pass
   `[measured]` (one satellite, two passes). All of them used steerable
   antennas; no omni result for a digital mode through a linear transponder
   was found.
8. **US rules allow the waveform but constrain the service.** On 2 m above
   144.1 MHz and on 70 cm, data emissions with unspecified digital codes are
   authorised within 20 kHz and 100 kHz `[standard]`; codes may not be used to
   obscure meaning `[standard]`; one-way transmissions are limited to listed
   categories `[standard]`; identification must be by CW, phone, RTTY in a
   specified code, or image `[standard]`; and the rule that authorises
   automatically controlled digital stations expressly does not apply to an
   Earth station `[standard]`. The modem's optional encryption falls under the
   prohibition on messages encoded to obscure meaning, whose only relevant
   exception is space telecommand `[standard]` `[review inference]`.
9. **No 2023–2026 change to the VHF/UHF digital rules was found.** The HF
   symbol-rate limit was replaced by a 2.8 kHz bandwidth limit from 8 January
   2024 `[standard]`; the companion proposal for VHF/UHF was not found to have
   been finalised; a January 2026 amendment concerns the 60 m band and a
   cross-reference in the 70 cm power rule `[standard]`.

## 1. The satellites and their status sources

Status moves quickly; each row carries the date of its source. Nothing here was
re-verified on 17 December 2026.

| Satellite | Transponder | Stated output | Beacon | Status source and date |
|---|---|---|---|---|
| RS-44 (DOSAAF-85) | V/u inverting, 145.935–145.995 up, 435.610–435.670 down, about 60 kHz | "Transmitter power is 5 W" (not said whether transponder or beacon) | 435.605 CW, "RS44" every 10 s; power not published | AMSAT page updated 27 Apr 2025; ARRL news 1 May 2020 `[documentation]` |
| AO-7 Mode B | U/v inverting, 432.125–432.175 up, 145.925–145.975 down | 8 W PEP | 145.9775 CW, 200 mW | AMSAT page (undated, © 2026); AMSAT live list 21 Feb 2026 `[documentation]` |
| AO-7 Mode A | V/a non-inverting, 145.850–145.950 up, 29.400–29.500 down | 2 W | 29.502, 200 mW | same |
| FO-29 | V/u inverting, 145.900–146.000 up, 435.800–435.900 down, 100 kHz | 1 W PEP shared across the passband | 435.795 CW (100 mW per a forum copy, second-hand) | ANS-081, 22 Mar 2026; live list 21 Feb 2026 `[documentation]` |
| AO-73 (FUNcube-1) | U/v inverting, 435.130–435.150 up, 145.950–145.970 down, 20 kHz | 300 mW PEP | 145.935 BPSK, 300 mW sunlit, 30 mW at night | AMSAT-UK page (read Dec 2026); live list 21 Feb 2026 `[documentation]` |
| JO-97 (JY1Sat) | U/v inverting, 435.100–435.120 up, 145.855–145.875 down | not found | telemetry inoperative | live list 21 Feb 2026 `[documentation]` |
| XW-3 (CAS-9, HO-113) | V/u inverting, 145.870 up, 435.180 down, 30 kHz | 20 dBm (100 mW) | CW 435.575, 20 dBm; GMSK 435.725, 23 dBm | User's Manual V2.0, 20 Jan 2022 `[documentation]`; current status not checked |
| TO-108 (CAS-6) | U/v inverting, 435.270–435.290 up, 145.915–145.935 down | not found | 145.910, carrier only | live list 21 Feb 2026: about 2 s on, 5 s off `[documentation]` |
| MO-122 (MESAT-1) | V/u inverting, 145.910–145.940 up, 435.810–435.840 down, 30 kHz | not published; 500 mW and 1 W were design-stage options (snippet, 2020) | 435.800, 1200 bps BPSK | live list 21 Feb 2026 `[documentation]` |
| Ten-Koh 2 | V/u inverting, 145.895–145.935 up, 435.875–435.915 down, 40 kHz | weaker than expected | weak CW 435.860 | ANS-081, 22 Mar 2026; scheduled two days a week `[documentation]` |
| QO-100 (Es'hail-2) | S/x non-inverting, 2400.000–2400.500 up, 10489.500–10490.000 down | not published | CW 10489.500 and 10490.000, 400 bit/s BPSK 10489.750, 8APSK 10489.9935; all ground-generated | AMSAT-DL guidelines (page read Dec 2026, band plan of 2020) `[documentation]` |

Further detail of what the sources say:

- RS-44 never separated from its Briz-KM upper stage; the stage rotates and
  AMSAT warns of strong signals with short, deep fading `[documentation]`.
  Its frequencies were not IARU-coordinated according to PA0DLO in April 2020
  `[operator report]`. An operator in July 2020 found the beacon fairly weak
  while transponder signals were strong `[operator report]` (one observer).
- AO-7 has run from its solar panels alone since 2002, works only in sunlight,
  alternates modes on a 24-hour timer, and may frequency-modulate its downlink
  when power is short `[documentation]`. Its 432 MHz uplink lies outside the
  435–438 MHz satellite segment and US use rests on an FCC waiver according
  to the AMSAT page `[documentation]`.
- The FUNcube-1 passband may sit up to 15 kHz higher than nominal depending
  on on-board temperature `[documentation]`. This is a transponder
  translation error that no orbit prediction supplies.
- The XW-3 telemetry frame carries "AGC voltage" and "VHF AGC voltage"
  channels, so that transponder has AGC `[documentation]`
  `[review inference]`. The QO-100 narrowband transponder was announced as a
  bent-pipe design with AGC `[documentation]` (DB2OS, 2016, as quoted in a
  reply).

## 2. Link budget elements

### 2.1 Path loss and slant range

| Slant range, km | 145.95 MHz, dB | 435.80 MHz, dB |
|---|---|---|
| 500 | 129.7 | 139.2 |
| 1000 | 135.7 | 145.2 |
| 1500 | 139.3 | 148.8 |
| 2000 | 141.8 | 151.3 |
| 3000 | 145.3 | 154.8 |
| 4000 | 147.8 | 157.3 |

All `[derived]` (script §1). QO-100 for comparison: 191.1–192.5 dB at
2400 MHz and 203.9–205.3 dB at 10.49 GHz between the sub-satellite point and
the edge of coverage `[derived]`.

Slant range at 10° elevation is 1.7–2.0 thousand km for 500–600 km orbits,
2.3 thousand km for 770–800 km, and 3.1–3.7 thousand km for RS-44 and AO-7;
at the horizon it reaches 2.6, 3.2 and 4.0–4.6 thousand km
`[derived]` (script §2). The 500–4000 km span in the brief therefore covers
every case except RS-44 and AO-7 below about 5° elevation.

The AMSAT/IARU link model (Jan King, version 2.5.5, read as a copy filled in
for another project) tabulates atmospheric gas loss of 1.1 dB at 10°
elevation and 0.4 dB at 30°, and mean ionospheric loss of 0.7 dB at 146 MHz
and 0.4 dB at 438 MHz, describing the ionospheric values as approximate means
`[documentation]`. A 2007 mailing-list note said the model did not deal
directly with linear transponders (search snippet, not opened); the copy read
has command and telemetry sheets only `[documentation]`.

### 2.2 Satellite power, sensitivity, gain and AGC threshold

Output powers are in the table above. Published receiver sensitivity, G/T or
AGC threshold exists for one satellite only:

- **AO-7.** The AMSAT page states that about −100 dBm at the Mode A repeater
  input gives 1 W output, needing about 90 W EIRP at 2000 miles with 3 dB of
  polarisation mismatch; and that about 50 W EIRP gives 3 W output in Mode B
  under the same conditions `[documentation]`. The Mode A statement is
  self-consistent with a 0 dBi satellite antenna (−99.3 dBm computed), giving
  130 dB of gain; the Mode B statement implies 146.1 dB of gain and full 8 W
  output at about 133 W EIRP at that range `[derived]` (script §4). With an
  assumed 600–1500 K receiver the Mode B noise output in 50 kHz would be
  170–420 mW, that is 13–17 dB below PEP `[derived]`.
- **RS-44.** The AMSAT Journal authors call its receiver very sensitive and
  its downlink strong `[operator report]`; no figure was found.
- **FUNcube-1, FO-29, CAS/XW, MESAT-1.** No sensitivity, gain or AGC threshold
  was found.
- **QO-100 narrowband.** The design assumed 50 simultaneous two-way carriers
  serving 100 users, with ground stations of 5–10 W PEP into a 75 cm dish of
  22.5 dBi `[documentation]`. In March 2019 the transponder gain was lowered:
  at one station the transponder noise went from 6–7 dB above receiver noise
  to within ±1 dB of it, and the beacon was then raised by 5.5 dB
  `[measured]` (one station, one change).

Because gain is unknown for most satellites, the script expresses it through
η, the fraction of PEP that is transponder noise with nobody transmitting.
AO-7 Mode B gives η of about −17 dB from documentation; −10 and −20 dB are
used as bracketing assumptions for the others `[review inference]`.

Satellite antennas are quarter-wave whips on XW-3 `[documentation]`; 0 dBi
towards the user is assumed throughout, and real patterns have nulls
`[review inference]`.

### 2.3 Ground omni antenna and receive noise temperature

No measured gain pattern for an amateur satellite omni (turnstile, eggbeater,
Lindenblad, quadrifilar) was opened; the May/June 2020 AMSAT Journal carries a
comparison of omni VHF antennas for LEO that was not available. 0 dBic
averaged over the pass is the assumption used, with 3 dB for polarisation and
pointing and 1 dB for atmosphere and ionosphere `[review inference]`.

Receive system temperature, referred to the antenna terminals (script §3):

| Case | Assumed inputs | Tsys |
|---|---|---|
| 435 MHz, mast-head preamp | NF 0.8 dB, 0.2 dB ahead, antenna 150–400 K | 225–475 K `[derived]` |
| 435 MHz, no preamp | 1.5–3 dB coax, radio NF 4 dB, antenna 150 K | 890–1310 K `[derived]` |
| 145 MHz, mast-head preamp | NF 0.8 dB, antenna 500–5000 K | 575–5075 K `[derived]` |
| 145 MHz, no preamp | 1.5 dB coax, radio NF 4 dB, antenna 500–1500 K | 1240–2240 K `[derived]` |

The link model's worked example at 437.5 MHz gives 376 K with a 60 K
low-noise amplifier and lists galactic noise of 20–84 K at that frequency
`[documentation]`. The man-made noise constants in script §3 are the
reviewer's recollection of Recommendation ITU-R P.372 and could not be checked
because the file exceeded the fetch limit. They suggest that at 145 MHz
external noise, not the preamplifier, sets the floor at most inhabited sites
(about 1500 K rural to 5200 K residential), while at 435 MHz external noise
is only about 75–250 K, so the receiver's own noise matters `[derived]`
(from those unverified constants). With the assumed radio noise figure
and coax loss, a mast-head preamplifier is then worth about 6–8 dB at 435 MHz
and little at 145 MHz `[derived]`. That difference partly offsets the 9.5 dB
extra path loss of a 70 cm downlink.

### 2.4 Published uplink power recommendations

| Satellite | What is published | Source |
|---|---|---|
| RS-44 | None on the AMSAT page. Practice: "minimum power practicable"; about 0.5 W at the radio behind more than 3 dB of loss into a small Yagi pair; 1–2 W from an IC-705 | AMSAT Journal May/June 2020; ANS-152 via AMSAT-SM, 31 May 2020; AMSAT-UK, 15 Aug 2021 `[operator report]` |
| AO-7 | About 50 W EIRP for 3 W out in Mode B and 90 W EIRP for 1 W out in Mode A, at 2000 miles | AMSAT page `[documentation]` |
| FO-29 | Minimum power; downlink at or below the CW beacon; reduce power if the passband weakens or gets noisy. One operator found 3–4 W normally enough | ANS-081, 22 Mar 2026 `[documentation]`; KG5CCI, Oct 2017 `[operator report]` |
| AO-73 | At most 5 W into 7 dBi (25 W EIRP); lower power also works | AMSAT-UK `[documentation]` |
| CAS/XW | None found in the XW-3 manual | `[documentation]` |
| MESAT-1 | None found | — |
| QO-100 | Downlink never stronger than the beacons; LEILA marks offenders. Design 5–10 W PEP into 75 cm; early users found 5 W at the dish too much and 2 W into 60 cm ample for SSB, 1 W for a 579 CW report | AMSAT-DL guidelines and 2019 presentation `[documentation]` `[operator report]` |

One low-power data point with a poor antenna exists: on 8 December 2013 an
operator transmitting 2.5 W into the stock flexible antenna of a portable
radio, apparently indoors, saw his own signal on the AO-73 downlink waterfall
`[operator report]` (one pass, elevation not recorded). Another operator noted
in 2016 that portable stations often run 5 W into a hand-held Yagi
`[operator report]`.

## 3. Expected C/N0 at an omni ground station

### 3.1 Downlink, by satellite class

Downlink C/N0 in dB-Hz at a 0 dBic antenna for the stated share of
transponder output, 0 dBi satellite antenna and 4 dB of other losses
`[derived]` (script §5b). "(a)" is the reference full-power user; the three
columns after it are the weaker signals asked for.

| Class and reference (a) | Condition | (a) | −10 dB | −20 dB | −30 dB |
|---|---|---|---|---|---|
| RS-44, 1 W of 5 W | 1200 km, preamp 300 K | 53.0 | 43.0 | 33.0 | 23.0 |
| | 2000 km, preamp 300 K (moderate) | 48.6 | 38.6 | 28.6 | 18.6 |
| | 4000 km, preamp 300 K | 42.6 | 32.6 | 22.6 | 12.6 |
| | 4000 km, no preamp 1400 K (severe) | 35.9 | 25.9 | 15.9 | 5.9 |
| AO-7 B, 3 W (documented drive) | 2000 km, 600 K (moderate) | 59.8 | 49.8 | 39.8 | 29.8 |
| | 4000 km, noisy 5000 K (severe) | 44.6 | 34.6 | 24.6 | 14.6 |
| AO-7 B, 0.2 W (beacon level) | 2000 km, 600 K | 48.1 | 38.1 | 28.1 | 18.1 |
| | 4000 km, noisy 5000 K | 32.8 | 22.8 | 12.8 | 2.8 |
| FO-29, 0.1 W (beacon level) | 2000 km, preamp 300 K (moderate) | 38.6 | 28.6 | 18.6 | 8.6 |
| | 4000 km, no preamp 1400 K (severe) | 25.9 | 15.9 | 5.9 | −4.1 |
| AO-73 class, 0.1 W of 0.3 W | 1000 km, 600 K | 51.1 | 41.1 | 31.1 | 21.1 |
| | 2000 km, 600 K (moderate) | 45.1 | 35.1 | 25.1 | 15.1 |
| | 2800 km, noisy 5000 K (severe) | 32.9 | 22.9 | 12.9 | 2.9 |
| XW-3 class, 30 mW of 100 mW | 2000 km, preamp 300 K (moderate) | 33.3 | 23.3 | 13.3 | 3.3 |
| | 3200 km, no preamp 1400 K (severe) | 22.6 | 12.6 | 2.6 | −7.4 |

Subtract 33.8 dB for signal-to-noise ratio in 2.4 kHz. The reference powers
for RS-44, AO-73 and XW-3 are the reviewer's assumptions; those for AO-7 and
FO-29 follow documented figures.

**Worst case.** The table holds the antennas at 0 dBi. An omni at low
elevation has ground-reflection lobing; a linear satellite antenna seen
through a circular omni loses 3 dB and a cross-polarised pair far more; RS-44
tumbles with its upper stage; and AO-7 can frequency-modulate
`[documentation]` `[review inference]`. A further 10–20 dB of short-term loss
on top of the "severe" rows is a reasonable planning bound but no source
measured it for an omni station; the propagation review covers fading
`[review inference]`.

### 3.2 Which leg limits

The transponder re-radiates its receiver noise. Call Y the ratio of that
pedestal, as received, to the ground receiver's own noise. The uplink C/N0
exceeds the downlink C/N0 by exactly 1/Y, so the link is uplink-limited when
the pedestal is heard above the receiver noise and downlink-limited otherwise
`[derived]`.

| Scenario (script §7) | Y at the omni | Y with a 12 dBic Yagi |
|---|---|---|
| RS-44-like, η −10 dB, 1500 km, 300 K | +0.3 dB | +12.3 dB |
| RS-44-like, η −10 dB, 3000 km, 300 K | −5.7 dB | +6.3 dB |
| RS-44-like, η −20 dB, 3000 km, 300 K | −15.7 dB | −3.7 dB |
| RS-44-like, η −20 dB, 3000 km, no preamp | −22.4 dB | −10.4 dB |
| FUNcube-like, η −10 to −20 dB, 1500 km, 1500 K | −4.7 to −14.7 dB | +7.3 to −2.7 dB |
| AO-7 B, documented gain, 3000 km, 1500 K | −7.2 dB | +4.8 dB |

All `[derived]`, with η assumed except for AO-7. The conclusion that an omni
station is downlink-limited in most geometries does not depend on the exact
η: it would take η near 0 dB (a transponder radiating mostly noise) to
reverse it at long range `[review inference]`. A station with a tracking Yagi
and preamplifier is often uplink-limited instead, which is why such operators
describe hearing the passband noise as the sign of an adequate receiver
(search snippet of an AMSAT-BB post, not opened).

For QO-100 the same quantity was measured: −1.5 dB on an off-focus 95 cm dish
described as equivalent to 60 cm, and 6–7 dB on a newer dish of unstated size
before the 2019 gain reduction `[measured]` (one observer). AMSAT-DL's
guidance is that once
the transponder noise is about 5 dB above the receiver noise a bigger antenna
gives no audible improvement `[documentation]`.

### 3.3 End-to-end examples with nobody else transmitting

Total C/N0 in dB-Hz for a ground EIRP into the model transponder, omni
receive (script §7) `[derived]`:

| Ground EIRP | RS-44-like, η −10 dB, 1500 km, preamp | RS-44-like, η −20 dB, 3000 km, preamp | RS-44-like, η −20 dB, 3000 km, no preamp | FUNcube-like, η −20 dB, 1500 km | AO-7 B, 3000 km, 1500 K |
|---|---|---|---|---|---|
| 3.5 W (5 W less feed loss) | 56.2 | 39.0 | 32.4 | 38.7 | 39.6 |
| 0.7 W | 51.0 | 32.0 | 25.4 | 31.8 | 32.7 |
| 70 mW | 41.0 | 22.0 | 15.4 | 21.8 | 22.7 |
| 7 mW | 31.0 | 12.0 | 5.4 | 11.8 | 12.7 |
| 0.7 mW | 21.0 | 2.0 | −4.6 | 1.8 | 2.7 |

The first column is the favourable end and the third the unfavourable end of
the same satellite: about 25 dB of spread at fixed EIRP from range,
preamplifier and the unknown gain, before any fading. Only the AO-7 column
rests on a documented gain. The model ignores other users, so these are upper
bounds whenever the AGC is active.

### 3.4 QO-100 for comparison

QO-100 has almost no Doppler, which is why it is in the brief, but it does not
suit omni antennas `[derived]` (script §10):

- Estévez measured the 400 bit/s beacon at 48 dB-Hz relative to the
  transponder's noise and about 44.5 dB-Hz at his receiver, a dish equivalent
  to 60 cm `[measured]` (one station, March 2019). The implied downlink-only
  figure is 46.5 dB-Hz `[derived]`.
- A 60 cm dish has about 34 dBi at 10.49 GHz `[derived]`. A beacon-level
  signal would therefore reach a 0 dBi antenna at about 12 dB-Hz, a 10 dBi
  horn at about 22 dB-Hz and a 20 dBi patch array at about 32 dB-Hz
  `[derived]`. User signals are required to stay at or below beacon level.
- On the uplink, 2 W into a 60 cm dish (24 dBW EIRP) was reported as ample for
  SSB `[operator report]`; 5 W into a 0 dBi antenna is 17 dB below that
  `[derived]`.
- The 2019 gain and beacon changes roughly cancel in downlink beacon power
  (gain down 6–7 dB, beacon up 5.5 dB), so these figures should still be of
  the right order `[review inference]`.
- A geostationary satellite at 25.9° E is below the horizon from Washington
  DC and from northern Maine `[derived]`. AMSAT-DL's own examples put Rio de
  Janeiro at 11° and Penang at 7° elevation, and name Brazil and Thailand as
  edge of coverage `[documentation]`.

## 4. Power sharing: what happens to a weak signal when a strong user appears

### 4.1 The mechanism

A linear transponder has a fixed peak output. Bruninga, Martinez and Kasal
state the two effects plainly: the strongest signal takes most of the power,
and when the AGC lowers the passband gain to protect against that signal,
everyone loses `[documentation]`. With an ideal AGC holding the output at
PEP, each signal's output is PEP times its share of the total input, so a
station X dB above the level that just reaches full output lowers every other
signal, and the noise pedestal, by X dB `[derived]`.

For a downlink-limited omni station the weak signal's C/N0 falls by the full
X dB; for an uplink-limited station it is unchanged until the pedestal sinks
below the receiver noise `[derived]`. Script §8 gives examples for a 5 W
transponder at 2000 km with a 300 K omni receiver: against a 25 W EIRP user
at the same range, a 100 mW signal receives 20 mW of output and arrives at
31.6 dB-Hz; against 1 kW it receives 0.5 mW and arrives at 15.6 dB-Hz
`[derived]`.

### 4.2 Measurements

The only quantitative study found is Estévez's analysis of QO-100's wideband
transponder (April 2023, about three weeks of spectra from one receiver)
`[measured]`:

- the beacon's downlink fell from 70.8 to 67.35 dB-Hz, a 3.45 dB loss, between
  an idle and a busy transponder, although its uplink power was constant;
- the transponder noise floor fell by 1.5 dB over the same change, less than
  the beacon because distortion products add to the floor;
- a 5 dB change of input power moved the output by only about 1.5 dB, so the
  transponder runs in compression, and intermodulation products of three
  narrowband stations were visible.

This is a geostationary wideband transponder, not a LEO SSB transponder, and
it shows compression in the amplifier rather than a named AGC loop. It
establishes the size of the effect in one well-run system: a few decibels
under ordinary loading.

### 4.3 Operator accounts for LEO and Phase 3 transponders

- FO-29, October 2017: a station that normally got in with 3–4 W could not,
  and the cause was traced to an MSK144 signal in the passband
  `[operator report]` (one pass). AMSAT's 2026 bulletin lists overload,
  distortion and temporary shutdown as risks of high-duty-cycle signals on
  FO-29, whose 1 W is shared across 100 kHz `[documentation]`.
- AO-7, Field Day 2016: the satellite was heard to switch to Mode A twice
  under strong uplinks `[operator report]` (one observer).
- AO-40: LEILA warned an over-strong station with a siren, briefly raised
  AGC across the satellite and notched the offending signal; one operator
  found that this kept 70 cm uplinks two to three S-units below the beacon
  and produced repeated fading for everyone, with sirens lasting up to five
  minutes `[operator report]` (one operator's page, 2001–2003). AMSAT-DL
  credits the original hybrid analogue/digital LEILA to Meinzer (DJ4ZC) and
  Vidmar (S53MV) `[documentation]`.
- QO-100: LEILA-2 is on the ground. It analyses the passband by FFT and puts a
  siren marker on stations above the beacon level; a notch is not possible
  because of the path delay; its parameters can be adjusted remotely
  `[documentation]`.
- A 2007 post records a strong station's belief that power did not matter
  because the AGC would level it, and the reply that the output is finite and
  shared `[operator report]`.

### 4.4 Syllabic pumping and intermodulation

An AGC that follows an SSB voice envelope modulates every other signal's
downlink level at speech rate, and a keyed CW signal does so at keying rate
`[review inference]`. No source gave attack or decay times, loop bandwidths
or measured modulation depth for RS-44, AO-7, FO-29, the FUNcube units, the
CAS/XW units or QO-100's narrowband transponder. DJ4ZC's note in the AMSAT-DL
presentation adds that where the transponder limits, weak signals are
suppressed relative to the noise `[documentation]`; the classical small-signal
suppression figures for limiters were not opened and are not quoted. For a
receiver that sums energy over 160 ms tones, level steps of several decibels
within a tone are plausible when a voice user is at the AGC threshold, but
this is unmeasured `[review inference]`.

## 5. Operating guidelines

**IARU Region 1** (VHF Handbook 10.03, February 2026) `[standard]`:

- societies accept the satellite sponsor's published instructions on operating
  times, output power and manner of operating, including the satellite's band
  plan (Warsaw 1975, reaffirmed Miskolc-Tapolca 1978);
- users are encouraged not to transmit unless they can monitor their own
  signal, to keep to the band plan with their mode, and to avoid long calls
  and slow operation;
- monitoring one's own downlink is given four purposes: not starting on a
  busy frequency, avoiding Doppler interference, noticing blocking caused by
  one's own signal so that power can be reduced, and hearing callers;
- 145.806–146.000 MHz is all-mode and satellite-exclusive with 12 kHz maximum
  bandwidth, and 435–438 MHz is satellite service; satellites using 145 MHz
  for transponders are encouraged to use it for downlinks only because of
  terrestrial interferers (Cavtat 2008);
- an unmanned station is defined as one that transmits while the licence
  holder is not present.

**AMSAT (North America).** The clearest current statement is the FO-29 item
in ANS-081 of 22 March 2026: minimum power, downlink at or below the CW
beacon, watch the passband and reduce power if it weakens or grows noisy
`[documentation]`. The AMSAT RS-44, AO-7 and live-satellite pages carry no
power rule or mode segments `[documentation]`. The FT4 group chose the bottom
of the passband, a 3 kHz slice starting 2 kHz above the lower edge, and
lowest possible power, and noted that RS-44 has no mode segments
`[operator report]`. A 2021 list thread (snippets only) shows the North
American habit of about 5 kHz above the bottom of the downlink and an
objection that FT4 is a key-down carrier and harder on the satellite than SSB
or CW.

**AMSAT-UK** for FUNcube-1: at most 25 W EIRP `[documentation]`.

**QO-100 narrowband** (AMSAT-DL page of 2018 with the band plan of 2020)
`[documentation]`:

- no uplink may produce a downlink stronger than the beacons; no numeric
  power limit is given; a LEILA siren means reduce power at once;
- maximum bandwidth 2.7 kHz; FM and digital FM modes are prohibited;
- segments: CW only 10489.505–10489.540; digital modes up to 500 Hz
  10489.540–10489.580; digital modes up to 2700 Hz 10489.580–10489.650; SSB
  only 10489.650–10489.745 and 10489.755–10489.850; mixed modes and contests
  10489.865–10489.990; guard bands around the beacons;
- full duplex is mandatory;
- gateway traffic and relaying are prohibited except in disaster
  communication; remote operation only of one's own station at one's own
  location with the ability to switch off at once; unmanned or automatic
  stations only for humanitarian disaster communication with permission from
  AMSAT-DL and the national regulator. The December 2020 announcement repeats
  that automatic or unattended operation needs a special licence and prior
  coordination.
- The QO-100 DX Club's advice for FT8: check level and frequency with a tune
  carrier first, use a TCXO or GPS-disciplined reference, and treat reports
  above +10 dB or repeated LEILA markers as proof of too much power
  `[operator report]`.

**Disputes.** October 2017: FT8 and MSK144 trials on FO-29 drew a call for
caution or abstention, with one operator arguing that experimentation was not
the problem and power was `[operator report]`. 2020–2021: the FT4 group's
deliberately low-power practice was published in the AMSAT Journal while list
members objected to continuous-carrier modes on shared passbands (snippet).
March 2026: AMSAT, citing JARL and a Japanese amateur, stated that digital
modes are outside FO-29's licence `[documentation]`. No AMSAT statement
forbidding digital modes on RS-44, AO-7 or MESAT-1 was found; the FT4 group
itself avoided FO-29 and AO-7 as power-sensitive `[operator report]`.

## 6. Existing weak-signal digital practice through linear transponders

### 6.1 FT4 and FT8 on LEO transponders

The AMSAT Journal article by Beumer, Bowker, Cardon, Parsons, Schumacher and
Wright (May/June 2020) is the best-documented case `[operator report]` unless
marked:

- satellites: XW-2 series, CAS-4A, CAS-4B and above all RS-44; ANS-152 lists
  XW-2A, B, C and F;
- Doppler: computer control of both frequencies from orbital elements.
  SatPC32 computes once per second with a temporary 5× or 10× rate;
  FlexSATPC goes to once per 100 ms. ANS-152 reports full copy of FT4 with
  200 ms updates across several passes, and that the fast setting was lost
  when SatPC32 closed;
- residual error: the RS-44 CW beacon, after Doppler removal with the newest
  elements, wandered by up to about 350 Hz from its value at closest approach
  on an 85° pass and 200 Hz on a 9° pass, and FT4 decoded through it
  `[measured]` (one satellite, two passes, one station);
- result: about 36 contacts among five stations on 21 June 2020 between about
  2350 and 0015 UTC; in the printed excerpts the decoder's measured
  signal-to-noise column runs from −5 to +10 dB and the exchanged reports from
  +8 to +14 dB; decodes occurred at acquisition of signal before the trace was
  visible;
- power and antennas: "minimum power practicable"; one station about 0.5 W
  with more than 3 dB of loss into a small Yagi pair; all stations had
  steerable antennas;
- interference: CW or voice landing in the FT4 slice did not stop decoding;
  an FT4 signal on top of an SSB contact would be disruptive (ANS-152).

Why FT4 and not FT8. ANS-152 says only that FT4 was the more robust format
and about 90 Hz wide `[operator report]`. The protocol paper supplies the
reason: FT4's tones are 20.83 Hz apart and its transmission lasts about 5 s,
against 6.25 Hz and 12.6 s for FT8 `[documentation]`. On a simulated channel
with 10 Hz of frequency spread FT8's threshold collapses from −20.8 to
−8.6 dB while FT4's moves from −17.5 to −12.2 dB `[modelled]`. Uncorrected
drift during a transmission acts similarly, so a few hertz per second of
residual drift costs FT8 its 3 dB advantage and more `[review inference]`.

Later practice: a 2021 AMSAT-SM guide drives an IC-705 at 1–2 W with
SDR-Console doing transmit Doppler correction, on AO-73 and RS-44; a later
note says WSJT-X Improved 2.7.1 can decode one's own signal in full duplex
(snippet) `[operator report]`. A 2021 list post reports Doppler calibration
within 10 Hz on RS-44 against 40–60 Hz on CAS-4A and B (snippet, not opened).
A thread title records an FT8 contact between W2JAZ and W5RKN through FO-29
in 2017 (not opened).

WSJT-X itself offers automatic Doppler tracking for Earth-Moon-Earth work
`[documentation]`; no LEO satellite tracking inside WSJT-X was found, and all
the reports above use an external tracking program.

### 6.2 QO-100

FT8 and FT4 are routine in the 500 Hz digital segment, with the stability
burden on the user's own converters rather than on Doppler
`[operator report]`. Estévez concluded in 2019 that the beacon-level limit of
about 45 dB-Hz left ample margin for digital signals in an SSB-sized channel
`[measured]` `[review inference]`. Numbers for typical FT8 uplink power were
not found.

### 6.3 PSK31 and other modes

- Bruninga (WB4APR), Martinez (G3PLX) and Kasal (OK2AQK), 27 November 2002,
  proposed a PSK31 transponder with a 10 m linear uplink and an FM downlink,
  precisely because PSK31's narrowness makes ordinary satellite use
  impractical under Doppler `[documentation]`. Their table for a 350 km orbit
  gives Doppler rates at 10 m of 0.1–9 Hz/s with an absolute worst case of
  16 Hz/s, at or below about 3 Hz/s for two thirds of the time
  `[modelled]`. They proposed that each user's software watch its own
  downlink in full duplex and steer the uplink so that all users hold fixed
  positions in the passband, and noted that G3PLX was working on a
  second-order tracking loop `[documentation]`. Twenty or more users were
  expected to fit in 3 kHz `[documentation]`.
- A 2014 bench test reported that PSK31 copy failed with 4 Hz/s of added
  Doppler rate (snippet, not opened). A US Naval Academy thesis implemented
  PSK31 Doppler estimation and pre-compensation in GNU Radio for a
  regenerative repeater (snippet, access refused).
- No account of PSK31 through AO-7, FO-29 or AO-40's analogue transponder,
  and no Doppler-corrected PSK31 terminal program for linear transponders,
  was found. ANS-081 names PSK31 and Olivia among the modes that FO-29 can
  technically pass, which suggests they have been tried `[review inference]`.
- No documented JT65, JT9, Q65, WSPR, JS8 or Hellschreiber contact through a
  LEO linear transponder was found. Absence here reflects the truncated
  search, not evidence that none exists.
- CW baseline: the WSJT-X guide states that on VHF and above its modes work
  at signal levels 10–15 dB below those needed for CW `[documentation]`.

### 6.4 Thresholds for comparison

WSJT-X 2.7.0, Table 7, 50 % decode probability in a 2500 Hz reference
`[documentation]`, with C/N0 and the equivalent in a 6.25 Hz bin
`[derived]` (script §9):

| Mode | Threshold, dB | C/N0, dB-Hz | In 6.25 Hz, dB | Bandwidth, Hz | Transmission, s |
|---|---|---|---|---|---|
| FT4 | −17.5 | 16.5 | +8.5 | 83.3 | 5.0 |
| FT8 | −21 | 13.0 | +5.0 | 50 | 12.6 |
| Q65-15A | −22.2 | 11.8 | +3.8 | 433 | 12.8 |
| JT65A | −25 | 9.0 | +1.0 | 177.6 | 46.8 |
| JT9A | −26 | 8.0 | 0.0 | 15.6 | 49.0 |
| Q65-60A | −27.6 | 6.4 | −1.6 | 108 | 51.0 |
| FST4-60 | −28.1 | 5.9 | −2.1 | 12.4 | 51.8 |
| WSPR | −31 | 3.0 | −5.0 | 5.9 | 110.6 |

The narrow, long modes carry a condition the guide states for FST4: transmit
and receive frequency changes and channel spread must each be small compared
with the keying rate `[documentation]`. That condition is what satellite
Doppler attacks.

## 7. "Not noticeably occupying the satellite"

**Bandwidth ratios.** Relative to 2.4 kHz a tone bin of 6.25 Hz gains
25.8 dB, 15.625 Hz 21.9 dB, 31.25 Hz 18.9 dB and 62.5 Hz 15.8 dB; relative to
the 2500 Hz reference the figures are 26.0, 22.0, 19.0 and 16.0 dB
`[derived]`. FT8's −21 dB in 2500 Hz is +5 dB in its own 6.25 Hz tone
spacing `[derived]`. For a 160 ms tone the energy ratio Es/N0 is C/N0 minus
8.0 dB `[derived]`.

**What others perceive.** The WSJT-X guide says signals become visible on a
waterfall near −26 dB and audible, to very good hearing, near −15 dB, both in
2500 Hz `[documentation]`. For a station that hears the pedestal, the
relevant ratio is signal to pedestal noise in its passband.

**Uplink EIRP for a given level relative to the pedestal** (script §6)
`[derived]`; the satellite receiver temperatures are assumptions:

| Uplink band and assumed Tsat | Equal to pedestal in 2.4 kHz, mW EIRP at 1000 / 2000 / 3000 / 4000 km |
|---|---|
| 145 MHz, 1000 K | 3 / 12 / 28 / 50 |
| 145 MHz, 3000 K | 9 / 37 / 84 / 150 |
| 435 MHz, 600 K | 17 / 67 / 150 / 267 |
| 435 MHz, 1500 K | 42 / 167 / 375 / 666 |

Ten decibels below the pedestal is one tenth of each figure; the "audible"
limit is about 15 dB below and the "visible" limit about 26 dB below, that is
roughly 1/30 and 1/400. On a 145 MHz uplink at 2000 km the audible limit is
therefore about 0.4–1.2 mW EIRP and the visible limit about 0.03–0.09 mW
`[derived]`. These rest on unverified satellite noise temperatures and a
0 dBi satellite antenna; ±6 dB is a fair uncertainty, more on a 145 MHz
uplink where the satellite also hears terrestrial interference, which the
IARU handbook calls well documented `[standard]` `[review inference]`.

An empirical cross-check suggests the model may be optimistic by 2–13 dB. The
one stated power in the FT4 reports is about 0.25 W at the antenna; with an
assumed 8 dBi that is about 1.5 W EIRP. If such a station produced the +8 to
+14 dB reports printed in the AMSAT Journal, 0 dB in 2500 Hz would correspond
to about 60–240 mW EIRP rather than the 12–37 mW modelled at 2000 km
`[review inference]`. The article does not tie those reports to that station,
the receiving stations may have been downlink-limited, and a decoder's
strong-signal reports are not calibrated power measurements, so this is a
caution about the model's absolute level, not a measurement.

**Power taken.** A signal equal to the pedestal in 2.4 kHz takes 0.24–2.4 mW
of a 1 W, 100 kHz transponder for η of −20 to −10 dB `[derived]` (script §9).
At these levels the signal does not move the AGC and takes a negligible share
of power; what remains is spectral occupancy of one narrow line.

**What the omni station then receives** (script §11) `[derived]`:

| Signal relative to pedestal in 2.4 kHz | Y = 0 dB | Y = −6 dB | Y = −10 dB | Y = −16 dB | Y = −22 dB |
|---|---|---|---|---|---|
| +20 dB (ordinary SSB user) | 50.8 | 46.8 | 43.4 | 37.7 | 31.8 |
| 0 dB | 30.8 | 26.8 | 23.4 | 17.7 | 11.8 |
| −10 dB | 20.8 | 16.8 | 13.4 | 7.7 | 1.8 |
| −15 dB (audible limit) | 15.8 | 11.8 | 8.4 | 2.7 | −3.2 |
| −26 dB (visible limit) | 4.8 | 0.8 | −2.6 | −8.3 | −14.2 |

Total C/N0 in dB-Hz. This table needs no knowledge of transponder gain: only
how far below the pedestal the signal sits and how well the omni station
hears the pedestal. It states the central trade of the whole proposal. A
signal that listeners cannot hear arrives at an omni station at 3–16 dB-Hz
for Y between −16 and 0 dB, which is the territory of FT8 at best and of
JT65- or WSPR-class integration times otherwise; a signal that nobody can see
on a waterfall arrives below 5 dB-Hz. Raising the signal to the pedestal, where it is plainly visible as a
thin line but 20 dB below an ordinary user and still a negligible power
draw, gives 12–31 dB-Hz `[derived]` `[review inference]`.

## 8. Regulation, described not advised

### 8.1 ITU Radio Regulations, Article 25

Read from an unofficial copy of the WRC-03 edition; the ITU's own text was
not opened `[standard]`:

- 25.2A: transmissions between amateur stations of different countries shall
  not be encoded to obscure their meaning, except control signals exchanged
  between earth command stations and space stations in the amateur-satellite
  service;
- 25.3: international third-party messages only in emergencies or disaster
  relief, subject to national decisions;
- 25.9: call signs at short intervals;
- 25.10 and 25.11: Section I applies to the amateur-satellite service;
  administrations authorising space stations must ensure enough earth command
  stations exist to stop harmful interference immediately.

A LEO pass over a border region is international by nature: stations in other
countries share the footprint `[review inference]`.

### 8.2 United States, 47 CFR Part 97

Read at Cornell LII in December 2026 through a text-extraction tool; wording
is paraphrased and paragraph numbers are as returned `[standard]` throughout
unless marked.

**The station.** An Earth station is an amateur station within 50 km of the
surface that communicates with space stations, or with other Earth stations
through objects in space (97.3(a)(16)). Any amateur station may be one; the
authorised segments include 144–146 MHz, 435–438 MHz and 2400–2450 MHz
(97.209). The satellite is the space station; it may automatically retransmit
and may transmit one-way (97.207).

**Emission and bandwidth.** On 2 m from 144.1 to 148.0 MHz, MCW, phone, image,
RTTY, data and test emissions are authorised under 97.307(f)(2), (5) and (8);
on 70 cm the whole band, adding spread spectrum, under (f)(6) and (8)
(97.305(c)). Under (f)(5), specified codes are limited to 19.6 kilobaud and
unspecified codes may be used within 20 kHz; under (f)(6), 56 kilobaud and
100 kHz (97.307). Data emissions include J2D and tone-keyed types (97.3(c)).
No transmission may occupy more bandwidth than its information rate and
emission type need, in line with good amateur practice (97.307(a)). A
6–125 Hz-spaced multi-tone waveform inside an SSB passband sits far inside
these limits `[review inference]`.

**Codes.** Specified codes are Baudot, AMTOR and ASCII, and any publicly
documented technique built on them (97.309(a)). Unspecified codes may be used
where 97.305(c) and 97.307(f) authorise them, except with stations in
countries lacking an agreement, and must not be used to obscure the meaning
of any communication; the FCC may order a station to stop using such a code,
to restrict its digital transmissions, or to keep a record convertible to the
original information (97.309(b)).

**Obscured meaning and encryption.** No amateur station may transmit messages
encoded for the purpose of obscuring their meaning, except as otherwise
provided in the rules (97.113(a)(4)). The provisions found that do provide
otherwise are: telecommand stations may use special codes intended to obscure
telecommand messages to a space station (97.211(b)); space telemetry may
consist of specially coded messages intended to facilitate communications or
related to the spacecraft's function (97.207(f)); and telemetry from a
station within 50 km of the surface is not treated as a code or cipher
intended to obscure meaning (97.217). None of these covers user message
content between two Earth stations. The modem's optional encryption would, if
used to hide message content, fall within the prohibition; the rule text
addresses obscuring meaning and does not speak to message authentication that
leaves content readable `[review inference]`. Addressing or timing that
depends on a key not publicly documented raises the same question about
obscuring and is not addressed in the texts read `[review inference]`.

**One-way transmissions.** Broadcasting and one-way communications are
prohibited except as specifically provided (97.113(b)). The permitted one-way
transmissions are brief ones to adjust the station, brief ones to establish
two-way communication, telecommand, emergency communication, code practice,
information bulletins and telemetry (97.111(b)), plus those authorised
elsewhere such as beacons. A page addressed to a particular amateur station
and answered by it is two-way communication; an unacknowledged one-way page
would have to fit one of the listed categories `[review inference]`.
Communications on a regular basis that could reasonably be furnished through
other radio services are also prohibited (97.113(a)(5)).

**Beacons.** A beacon transmits to observe propagation or for related
experiments (97.3(a)(9)). It is limited to 100 W, one channel per band per
location, and may be automatically controlled only on 28.20–28.30,
50.06–50.08, 144.275–144.300, 222.05–222.06 and 432.300–432.400 MHz and on
33 cm and shorter bands (97.203). The satellite segments are not in that
list.

**Control.** Every station needs a control point; under local or remote
control the control operator is at it; only stations specifically designated
elsewhere in Part 97 may be automatically controlled (97.109). The section on
automatically controlled digital stations allows automatic control of RTTY or
data on 6 m and shorter bands, but states that it does not apply to an
auxiliary, beacon, repeater, Earth, space or space telecommand station
(97.221(a)). Section 97.209 contains no automatic-control provision. On that
reading an Earth station's transmissions need a control operator at a local
or remote control point `[review inference]`. Remote control requires an
adequate control link, a limit of three minutes of transmission if the link
fails, and protection against unauthorised transmissions (97.213).

**Identification.** Every station except a space or telecommand station must
send its call sign at the end of each communication and at least every ten
minutes, by CW, by phone in English, by RTTY in a specified digital code when
any part of the communication is RTTY or data, or by image (97.119). An
unspecified code is not among the listed means `[review inference]`.

**Power and sharing.** Minimum power necessary; 1.5 kW PEP ceiling; on 70 cm,
50 W PEP in listed areas near certain military installations, with an
exception allowing Earth and telecommand stations up to 611 W ERP on
435–438 MHz with the antenna's lower half-power point more than 10° above the
horizon (97.313). Licensees must cooperate in choosing frequencies and no
frequency is assigned for exclusive use (97.101).

### 8.3 Rule changes, 2023 to 2026

- 88 FR 85126, 7 December 2023, effective 8 January 2024 (WT Docket 16-239,
  FCC 23-93): the 300 baud limit on HF data was replaced by a 2.8 kHz
  bandwidth limit; 97.307(f)(4) was removed and reserved `[standard]`. The
  companion further notice proposed removing baud limits on VHF and UHF while
  keeping the 20 kHz and 100 kHz bandwidths (ARRL news, snippet). The LII
  text read in December 2026 still carries the 19.6 and 56 kilobaud limits,
  and ARRL's list of recent FCC actions shows nothing after December 2023, so
  no final VHF/UHF action was found `[review inference]`.
- 91 FR 1431, 14 January 2026, effective 13 February 2026 (ET Docket 23-120,
  FCC 25-60): implements WRC-15 for the 60 m band and updates the footnote
  cross-reference in 97.313(f); nothing in it touches 2 m, the satellite
  segments, symbol rates or codes `[standard]`.
- 97.207 (space stations) lists amendments at 88 FR 21451 (10 April 2023) and
  89 FR 65223 (9 August 2024); the current text carries orbital-debris and
  disposal showings for the satellite licensee `[standard]`. These bind
  satellite builders, not users.
- 22 March 2026: AMSAT's statement on FO-29's licence, above. This is a
  clarification of an existing foreign licence, not a rule change
  `[documentation]`.

### 8.4 Other administrations

- **Japan.** FO-29's permit from the Ministry of Internal Affairs and
  Communications lists A1A and J3E as the only emissions on the transponder
  downlink, as reported by AMSAT with credit to JARL `[documentation]`. This
  is the one found case of a satellite's own licence restricting what users
  may send through it.
- **Qatar and Germany (QO-100).** The transponder is a hosted payload;
  AMSAT-DL acts for the Qatar Amateur Radio Society and Es'hailSat, and its
  guidelines carry the restrictions in §5 `[documentation]`.
- **United Kingdom.** Ofcom's licence documents refused automated access and
  were not read. Search snippets indicate a revised licence in force from
  February 2024 that permits beacons, repeaters and gateways without a
  variation in most cases, requires remote-control links for unattended
  equipment to be adequately protected, introduces a "data station", and
  allows low-power airborne use. The RSGB band plan lists 145.806–146.000 MHz
  as exclusively amateur-satellite, all modes including machine-generated
  modes `[documentation]`. The UK encryption condition was not read and is
  not characterised here.
- **CEPT.** No CEPT document was opened. The IARU Region 1 material in §5 is
  the common European band-planning reference.

## Implications for the four compensation routes

These are constraints and options drawn from the above, with their
uncertainty; they are not recommendations.

**Route 1, open-loop prediction.** It costs no transponder power and no
transmission, so no operating guideline bears on the prediction itself.
Existing FT4 practice is this route with fresh elements and fast updates, plus
a live view of the operator's own downlink; the one measurement of it left
200–350 Hz of slow residual on the RS-44 beacon over a pass `[measured]` (two
passes). Two things prediction does not supply: the transponder's translation
offset, which on FUNcube-1 moves by up to 15 kHz with temperature
`[documentation]`, and for which one operator reported calibration within
10 Hz on RS-44 but 40–60 Hz on CAS-4A and B (snippet); and the level of one's
own downlink. Transmitting without hearing one's own downlink runs against the
IARU Region 1 recommendation and is forbidden outright on QO-100
`[standard]` `[documentation]`. A single-receiver transceiver cannot provide
that monitoring by itself; the station-hardware review covers this
`[review inference]`.

**Route 2, the beacon.** Receiving a beacon is unregulated and free of
transponder load. Beacon-level downlinks arrive at an omni at roughly
26–47 dB-Hz for FO-29 and 33–51 dB-Hz for AO-7, by the tables above
`[derived]`; RS-44's beacon power is unpublished and was called weak by one
observer `[operator report]`. Beacons are keyed (CW, BPSK), and TO-108's are
currently bare carriers `[documentation]`. A beacon gives downlink Doppler
at its own frequency; whether it shares the transponder's local oscillator,
and so whether it also calibrates the translation offset, was not found for
any satellite.

**Route 3, sounding through the satellite.** This is a transmission through a
shared transponder and every guideline in §5 applies. Under Part 97 the
nearest listed one-way category is a brief transmission to adjust the
station, and test emissions are authorised on both bands; identification and
a control operator at a control point are still required, and no provision
for automatic control of an Earth station was found
`[standard]` `[review inference]`. Technically the numbers are favourable: a
sounding signal at the pedestal level needs tens of milliwatts EIRP and
reaches an omni at 12–31 dB-Hz with no other users `[derived]`, and a
measurement, unlike a message, can integrate. Against that:

- a strong user's AGC action can remove anything from a few decibels
  (3.45 dB measured on QO-100's wideband transponder) to 16 dB or more in the
  worked examples, without warning `[measured]` `[derived]`;
- FO-29's licence lists only CW and SSB emissions `[documentation]`;
- QO-100 excludes automatic stations `[documentation]`.

Using the route sparingly has support in the sources: the objection recorded
against digital modes is to duty cycle and power, not to experimentation
`[operator report]`.

**Route 4, other users' signals.** Ordinary users are 20–30 dB above a
paging-level signal and arrive at an omni at roughly 32–51 dB-Hz
`[derived]`, so they are detectable. Their frequencies are whatever their
own Doppler control or hand tuning produced. The one measurement of computer
Doppler correction left 200–350 Hz of slow wander over a pass `[measured]`,
and SSB voice has no carrier. Other users' signals are therefore better
evidence of the transponder's translation offset, passband edges and AGC
state than of Doppler to the precision a 6.25 Hz lattice needs
`[review inference]`. The same signals are the ones that pump the AGC.

**Across all routes.** The omni downlink is the weak leg, so anything that
improves the receive side (a mast-head preamplifier on 70 cm, a quiet site on
2 m, choosing the higher-power satellites) buys decibels that uplink power
cannot, because uplink power is capped by the wish to stay unnoticed
`[derived]` `[review inference]`. Of the current satellites, RS-44 and AO-7
have the most downlink power and AO-7 is the only one with documented gain;
FO-29 and QO-100 are excluded by their terms. For a signal 10 dB below the
pedestal the modelled omni C/N0 spans about 1–21 dB-Hz on an RS-44-like
transponder and about 9–18 dB-Hz at 1500 km on a 300 mW CubeSat transponder
(less at longer range), the spread
coming mostly from the unknown transponder gain `[derived]`.

## What this review could not establish

- Receiver sensitivity, gain, noise figure, AGC threshold or AGC time
  constants for RS-44, FO-29, the FUNcube units, the CAS/XW units and
  MESAT-1. Every end-to-end figure for those satellites rests on an assumed
  noise fraction η and assumed receiver temperatures.
- RS-44's beacon power and whether the "5 W" figure is transponder PEP.
- Any measurement of the transponder noise pedestal of a LEO linear
  transponder at a ground station, with or without a directional antenna.
- Any measured gain pattern or pass-averaged gain for an amateur omni
  satellite antenna, and any measured receive noise temperature at 145 or
  435 MHz for such an installation. Recommendation ITU-R P.372 (current
  edition P.372-18, September 2026) could not be opened; the man-made noise
  constants in the script are from memory.
- Any digital-mode contact through a linear transponder made with omni
  antennas at both ends, or even at one end.
- Syllabic-rate modulation depth on bystander signals, and intermodulation
  levels, for any LEO transponder.
- PSK31, JT65, JT9, Q65, WSPR, JS8 or Hellschreiber results through AO-7,
  FO-29, AO-40 or RS-44, and any Doppler-corrected PSK31 software for linear
  transponders. The search budget ended before these were pursued.
- Whether 47 CFR 97.109 still contains a paragraph on third-party
  communications under automatic control; the text returned had paragraphs
  (a) to (d) only. Sections 97.115 (third-party communications) and 97.303
  (sharing on 70 cm) were not read.
- The official ITU text of Article 25, the eCFR text of Part 97, the FCC's
  2023 further notice itself, any FCC interpretation of "obscuring meaning"
  as applied to authentication or keyed addressing, and any enforcement
  history.
- UK licence wording on encryption, unattended operation and identification;
  CEPT recommendations; Japanese rules beyond the FO-29 statement; and
  whether other satellites' licences restrict emissions as FO-29's does.
- Satellite status on 17 December 2026. The newest status source is
  22 March 2026.
- Whether the gap of up to about 13 dB between the modelled pedestal-equal
  EIRP and the FT4 reports reflects the model, the receivers, or the reports.

## Sources

Marks: **opened** = the relevant part was read (web pages through a
text-extraction tool that returns a summary; PDFs as extracted text);
**snippet** = seen only as a search-result extract, equivalent to "abstract
only"; **second-hand** = cited through the named source. No DOI or arXiv
identifier is given because none was seen.

### Regulations and standards

- 47 CFR Part 97 at Cornell LII, sections
  [97.3](https://www.law.cornell.edu/cfr/text/47/97.3),
  [97.101](https://www.law.cornell.edu/cfr/text/47/97.101),
  [97.109](https://www.law.cornell.edu/cfr/text/47/97.109),
  [97.111](https://www.law.cornell.edu/cfr/text/47/97.111),
  [97.113](https://www.law.cornell.edu/cfr/text/47/97.113),
  [97.119](https://www.law.cornell.edu/cfr/text/47/97.119),
  [97.203](https://www.law.cornell.edu/cfr/text/47/97.203),
  [97.207](https://www.law.cornell.edu/cfr/text/47/97.207),
  [97.209](https://www.law.cornell.edu/cfr/text/47/97.209),
  [97.211](https://www.law.cornell.edu/cfr/text/47/97.211),
  [97.213](https://www.law.cornell.edu/cfr/text/47/97.213),
  [97.217](https://www.law.cornell.edu/cfr/text/47/97.217),
  [97.221](https://www.law.cornell.edu/cfr/text/47/97.221),
  [97.305](https://www.law.cornell.edu/cfr/text/47/97.305),
  [97.307](https://www.law.cornell.edu/cfr/text/47/97.307),
  [97.309](https://www.law.cornell.edu/cfr/text/47/97.309),
  [97.313](https://www.law.cornell.edu/cfr/text/47/97.313) — **opened**
  (December 2026; amendment notes run to 91 FR 1431).
- FCC, "Amateur Radio Service Rules To Permit Greater Flexibility in Data
  Communications", final rule, 88 FR 85126, 7 December 2023,
  [govinfo PDF](https://govinfo.gov/content/pkg/FR-2023-12-07/pdf/2023-26770.pdf)
  — **opened**.
- FCC, "Implementation of the Final Acts of WRC-15 …", final rule,
  91 FR 1431, 14 January 2026,
  [govinfo](https://www.govinfo.gov/link/fr/91/1431?link-type=html) —
  **opened** (summary and Part 97 amendatory text).
- ARRL, [Recent FCC Actions](https://www.arrl.org/Recent-FCC-Actions) —
  **opened**.
- ITU Radio Regulations, Article 25, WRC-03 edition,
  [unofficial copy hosted by LRAL](https://lral.lv/oldwww/hp/yl2dx/S25.html)
  — **opened**; not the ITU's own publication.
- IARU Region 1, VHF Handbook version 10.03, February 2026,
  [PDF](https://www.iaru-r1.org/wp-content/uploads/2026/02/VHF_Handbook_V10_03_final.pdf)
  — **opened** (144 and 430 MHz band plans, satellite chapter, definitions).
- RSGB, [144 MHz band plan](https://rsgb.org/main/operating/band-plans/vhf-uhf/144mhz-band/)
  — **opened**.

### Satellite operators and AMSAT organisations

- AMSAT, [AO-7](https://www.amsat.org/two-way-satellites/ao-7/) — **opened**.
- AMSAT, [RS-44](https://www.amsat.org/two-way-satellites/rs-44/), updated
  27 April 2025 — **opened**.
- AMSAT, [FO-29](https://www.amsat.org/two-way-satellites/fo-29-jas-2/) —
  **opened**.
- AMSAT, [Live Linear Satellites](https://www.amsat.org/live-linear-satellites-2/),
  updated 21 February 2026 — **opened**.
- AMSAT News Service, [ANS-081](https://www.amsat.org/ans-081-amsat-news-service-bulletins/),
  22 March 2026 — **opened**.
- ARRL, [RS-44 transponder now active](https://www.arrl.org/news/russian-dosaaf-85-rs-44-amateur-radio-satellite-transponder-now-active),
  1 May 2020 — **opened**.
- ARRL, [Caution urged in using high duty cycle digital modes on satellites](https://www.arrl.org/news/caution-urged-in-using-high-duty-cycle-digital-modes-on-satellites),
  27 October 2017 — **opened**.
- AMSAT-UK, [FUNcube-1](https://amsat-uk.org/satellites/comms/funcube-1/) —
  **opened**.
- AMSAT-UK, [posts tagged WSJT-X](https://amsat-uk.org/tag/wsjt-x/)
  (15 August 2021 and 22 October 2017) — **opened**.
- AMSAT-UK, [Es'hail-2 / QO-100](https://amsat-uk.org/satellites/geo/eshail-2/)
  — **opened**.
- AMSAT-DL, [QO-100 NB transponder bandplan and operating guidelines](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines)
  — **opened**.
- AMSAT-DL, [New QO-100 band plan](https://amsat-dl.org/en/new-qo-100-band-plan/),
  23 December 2020 — **opened**.
- P. Gülzow (DB2OS), AMSAT-DL presentation on Es'hail-2 / QO-100, 2019,
  [PDF](https://amsat-dl.org/wp-content/uploads/2018/09/EsHail2-AMSAT-DL-latest.pdf)
  — **opened** (includes K. Meinzer's note on transponder gain, in German).
- CAMSAT, XW-3 (CAS-9) Amateur Radio Satellite User's Manual V2.0,
  20 January 2022,
  [PDF](https://www.amsat.org/wordpress/wp-content/uploads/2022/01/XW-3_CAS-9_Amateur_-Radio_Satellite_Users_Manual_V2.0.pdf)
  — **opened**.

### Technical documents and software documentation

- J. A. King (W3GEY/VK4GEY), AMSAT/IARU Annotated Link Model System,
  version 2.5.5, as a copy completed for another project,
  [PDF](https://community.libre.space/uploads/short-url/zC5qvNdR3BAPOp7jXcLL5Hww06.pdf)
  — **opened** (loss tables, noise tool, revision list).
- S. Franke, B. Somerville and J. Taylor, "The FT4 and FT8 Communication
  Protocols", QEX, July/August 2020,
  [PDF](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf) — **opened**.
- J. Taylor, WSJT-X User Guide, version 2.7.0,
  [PDF](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.pdf) —
  **opened** (introduction, sections 7 and 18).
- D. Beumer et al., "Operating WSJT-X FT4 on Satellites", The AMSAT Journal
  43(3), May/June 2020, pp. 19–20,
  [PDF excerpt](https://www.flexradio.com/wp-content/uploads/assets/The-AMSAT-Journal-May-June-2020-FT4.pdf)
  — **opened**.
- B. Bruninga, P. Martinez and M. Kasal, "PSK-31 Linear/FM Satellite
  Transponder", 27 November 2002,
  [archived PDF](https://www.radio.feec.vutbr.cz/esl/files/Projects/PCSAT2/PSKsat%20DESIGN%20NOTES.pdf)
  — **opened**.

### Measurements by individuals

- D. Estévez, [QO-100 beacons power](https://destevez.net/?p=6228),
  3 March 2019 — **opened**.
- D. Estévez, [Changes to the QO-100 NB transponder settings](https://destevez.net/?p=6262),
  14 March 2019 — **opened**.
- D. Estévez, [Measuring the QO-100 WB transponder power budget](https://destevez.net/?p=13933),
  2 April 2023 — **opened**.
- D. Estévez, [More about the QO-100 WB transponder power budget](https://destevez.net/?p=14088),
  9 April 2023 — **opened**.

### Operator reports

- AMSAT-SM, [FT8/FT4 via linear satellites (ANS-152)](https://amsat.se/?p=13201),
  31 May 2020 — **opened**.
- N. Janssen (PA0DLO) and I. Blinov (RW3XL), AMSAT-BB,
  [DOSAAF-85 transponder activation](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-April/077227.html),
  30 April 2020 — **opened**.
- Z. Metzinger (N0ZGO), AMSAT-BB,
  [Orbit visualization & antenna performance](https://mail.amsat.org/archives/pipermail/amsat-bb/2020-July/078878.html),
  23 July 2020 — **opened**.
- P. Stoetzer (N8HM) and W. Dirks (AC0RA), AMSAT-BB, power for AO-73,
  8–9 December 2013:
  [047571](https://mail.amsat.org/archives/pipermail/amsat-bb/2013-December/047571.html),
  [047573](https://mail.amsat.org/archives/pipermail/amsat-bb/2013-December/047573.html),
  [047578](https://mail.amsat.org/archives/pipermail/amsat-bb/2013-December/047578.html)
  — **opened**.
- J. A. Fernández (EA4CYQ), AMSAT-BB,
  [Alligators or with poor knowledge](https://mail.amsat.org/archives/pipermail/amsat-bb/2007-April/004327.html),
  25 April 2007 — **opened**.
- AMSAT-BB, [A satellite transponder is a shared resource](https://mail.amsat.org/archives/pipermail/amsat-bb/2016-December/061514.html),
  11 December 2016 — **opened**.
- G. Henry (KA3HSW) quoting P. Gülzow, AMSAT-BB,
  [First demo of ground-based LEILA-2](https://mail.amsat.org/archives/pipermail/amsat-bb/2016-June/059217.html),
  26–27 June 2016 — **opened**.
- ZF1DC, [AO-40 page](https://www.qsl.net/zf1dc/AO40.htm), 2001–2003 —
  **opened**.
- A. Fernández, [AO-40 operations](https://www.qsl.net/kc2hax/ao40/ao40.htm),
  2001 — **opened**; contains no LEILA or AGC information.
- QO-100 DX Club, [Operating tips](https://qo100dx.club/operating-tips) —
  **opened**.
- DK3WN, [QO-100](https://www.dk3wn.info/wp/satelliten/qo-100/) —
  **opened**.
- FlexRadio community,
  [Amazing new LEO satellite RS-44](https://community.flexradio.com/discussion/7996519/amazing-new-leo-satellite-rs-44),
  May 2020 — **opened**; no power or antenna data.

### Not opened

- eCFR, [Part 97](https://www.ecfr.gov/current/title-47/chapter-I/subchapter-D/part-97)
  — refused (redirect to an unblock page); LII used instead.
- FCC further notice, 2023-26769,
  [Justia copy](https://regulations.justia.com/regulations/fedreg/2023/12/07/2023-26769.html)
  — refused; known from an
  [ARRL news item](https://www.arrl.org/news/bandwidth-limits-replace-symbol-rates-on-the-hf-bands-other-bands-open-for-comment)
  (**snippet**).
- Recommendation ITU-R P.372-18 (September 2026),
  [PDF](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-18-202609-I!!PDF-E.pdf),
  and P.372-16 — larger than the fetch limit.
- Ofcom amateur licence documents, for example the
  [licence terms](https://www.ofcom.org.uk/__data/assets/pdf_file/0027/62991/amateur-terms.pdf)
  — refused; **snippet** only.
- AMSAT-BB HyperKitty threads, all refused, **snippet** only:
  [Digital Modes on Linear Sats](https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/thread/5MQI2WTSOV7M2FJ6XBISZMTORTINY62X);
  [Measuring Doppler Calibration with FT4](https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/thread/Y34UX5KUSWA5G6HEMM7D22KKSVJZY6I7);
  [a noise-floor reference post](https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/message/Z53QC6M6RQCECNQ72N6ZBFXL7WGDVDH6);
  [FT8 QSO on FO-29](https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/thread/S7WU3SRI65LBIOBWGV6ASH7U4WTJ4QAJ);
  [MO-122 beacon level](https://mailman.amsat.org/hyperkitty/list/amsat-bb@amsat.org/thread/F2CS4QSDDBXC5JGLLIMCOWIWB2F3KNJP).
- [aprs.org PSK-31 transponder page](https://www.aprs.org/psk31uplink.html)
  and the KA3WCA Doppler test — refused; the archived design notes above
  were used.
- M. Lanoue, US Naval Academy thesis on PSK31 Doppler compensation,
  [DTIC](https://apps.dtic.mil/sti/pdfs/ADA604772.pdf) — refused.
- JARL FO-29 page, ARRL 2001 AO-40 bulletins and two archived QST satellite
  articles — not found at the addresses tried.
- FO-29 beacon power of 100 mW — **second-hand** through a forum copy
  surfaced by search.
- LTM-1 output options of 500 mW and 1 W — **snippet** of a 2020 AMSAT LTM
  list post.
- AMSAT symposium proceedings on AO-40's LEILA, the AMSAT Journal omni
  antenna comparison (May/June 2020, pp. 26 ff.), and Jan King's AO-7
  articles — not attempted or not available.

## Brief

Objective given: establish, with documented numbers and their uncertainty,
what carrier-to-noise-density a low-power omni station can expect through
each class of linear transponder, how the transponder treats a weak signal
when strong users are present, what earlier weak-signal digital use of these
transponders has shown, and what guidelines and rules constrain a
paging-like, low-duty, low-power service.

Key questions given:

- Link budget elements with sources: satellite receiver sensitivity or G/T;
  transponder gain and AGC threshold; downlink PEP and antenna; the
  transponder noise pedestal as heard on the ground; path loss ranges at 145
  and 435 MHz for slant ranges 500–4000 km (and QO-100 at 2.4/10.5 GHz for
  comparison); ground omni antenna gain; typical receive system noise
  temperature with and without a mast-head preamplifier; published uplink
  power recommendations per satellite (RS-44, AO-7, FO-29, the FUNcube
  family, CAS/XW series, MESAT-1, QO-100). Sources: the AMSAT/IARU link
  budget spreadsheet (Jan King), satellite handbooks, AMSAT Journal, operator
  measurements. From these, estimate the downlink C/N0 at an omni ground
  station for (a) a typical full-power user and (b) a signal 10, 20 and
  30 dB weaker, and say whether the uplink or the downlink limits it. Show
  the arithmetic.
- Power sharing: a linear transponder divides its output among all signals
  and its AGC follows the strongest. What happens to a weak signal when a
  strong SSB or CW user appears (gain compression in dB, pumping at syllabic
  rate, intermodulation)? Sources on AGC time constants and "alligator"
  problems, LEILA on AO-40 and QO-100.
- Operating guidelines: AMSAT-NA and AMSAT-DL guidance on uplink power ("no
  stronger than the beacon"), band plans inside transponder passbands (where
  digital modes go), the QO-100 narrowband transponder operating guidelines
  and band plan (power limit, permitted modes and widths, rules on unattended
  or automatic transmissions), any AMSAT statements or community disputes
  about FT8/FT4 or other digital modes on linear satellites.
- Existing weak-signal digital practice through linear transponders: FT4 and
  FT8 on RS-44, AO-7, FO-29 and QO-100 (how operators handle Doppler, what
  works and what fails, why FT4 is preferred, reported SNRs and powers),
  earlier PSK31 experiments on AO-7/FO-29/AO-40 and tools written for
  Doppler-corrected PSK31, JT65/JT9/Q65/WSPR/JS8 through satellites,
  Hellschreiber and CW baselines. Any documented results with omni antennas
  or QRP power (1–5 W) on each satellite.
- "Not noticeably occupying the satellite": what uplink EIRP keeps a
  narrowband signal below the transponder noise pedestal as heard by ordinary
  stations in a 2.4 kHz SSB bandwidth, and what processing gain a tone of
  6.25–62.5 Hz bandwidth has relative to that; compare with FT8's threshold
  of about −21 dB in 2500 Hz.
- Regulation, described not advised: ITU Radio Regulations Article 25 (25.2A
  on encoding to obscure meaning); US FCC Part 97 sections on earth stations
  and space stations (97.207, 97.209, 97.211), prohibited transmissions
  including messages encoded to obscure meaning (97.113), one-way
  transmissions (97.111), beacons (97.203), automatic control and
  automatically controlled digital stations (97.109, 97.221), station
  identification with digital codes (97.119), unspecified digital codes and
  public documentation (97.309), emission and bandwidth limits on 2 m and
  70 cm (97.305, 97.307), power (97.313); the satellite sub-bands 145.8–146
  and 435–438 MHz and IARU band plans; anything materially different in UK
  (Ofcom) and CEPT practice. Note that this project's modem has optional
  encryption, which amateur rules generally prohibit; say what the rules say
  about it. Record rule changes from 2023–2026 if any.

Constraints given: US rules first, others briefly; a description of sources,
not legal advice; moderate through worst case for link figures; do not
overstate.
