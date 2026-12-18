# Link budget, coexistence and rules: what reaches an omni antenna, and at what cost to others

17 December 2026 · synthesis of evidence reviews; figures mostly derived from documented and assumed inputs, few measured · research only: no modem code changed · not legal advice

Built from [the link-budget and rules review][link] and its [script output][out], with parts of seven other reviews, linked where used.

The aim is a very reliable, convenient paging-like service between two stations with omnidirectional antennas, at uplink power low enough that other users of the transponder do not notice it. The reviews show these aims pulling against each other, without showing that they cannot be met. An omni station hears a low-orbit linear transponder through the downlink leg alone, so gain the transponder gives up to a strong user is lost in full. A signal held below what other operators can hear reaches an omni antenna at about **3 to 16 dB-Hz** when the omni station hears the pedestal 16 to 0 dB below its own receiver noise, and at about −3 dB-Hz when the pedestal is 22 dB below (the modelled case with no preamplifier); one held off their waterfalls arrives at **under 5 dB-Hz** `[derived]`. The modem's provisional planner model puts a ten-bit word at **15.9 to 17.4 dB-Hz** before losses, reserve and fading. Raised to the pedestal, the transponder's own noise as radiated on the downlink, the signal reaches 12 to 31 dB-Hz (pedestal 22 to 0 dB below the receiver's noise) at negligible cost in transponder power, but is then a visible thin line. Only AO-7's transponder gain is documented; every other gain and every receiver temperature is assumed. No pedestal has been measured for a low-orbit transponder, and no digital contact with an omni antenna at either end was found. FO-29's licence excludes digital modes, QO-100's guidelines exclude unattended stations outside disaster use, and, on the review's reading of the United States rules, a private key used to hide content falls within the prohibition on obscuring meaning and an Earth station needs a control operator at a local or remote control point `[review inference]`. Public-key operation, keyed addressing, unacknowledged one-way pages and identification are left for the operator to settle.

## How to read the figures

- **C/N₀** is carrier power over noise power density, in dB-Hz. Signal-to-noise ratio in 2.4 kHz is C/N₀ − 33.8 dB; one 160 ms tone's energy over noise density is C/N₀ − 8.0 dB `[derived]`.
- **EIRP** is transmitter power times antenna gain. **Y** is the pedestal as received, relative to the ground receiver's own noise; **η** the share of the transponder's peak output (PEP) that is pedestal when nobody transmits; **ρ** a signal's power relative to the pedestal in 2.4 kHz.
- `[derived, this note]` marks arithmetic done here; other labels are the reviews'.

## Documented and assumed inputs

All link figures come from one bent-pipe model ([§2][link-s2]; [script][out]).

| Input | Standing | Values |
|---|---|---|
| Transponder output | `[documentation]` | AO-7 Mode B 8 W PEP; RS-44 "5 W", not said whether PEP; FO-29 1 W including a 100 mW beacon; AO-73 300 mW PEP; XW-3 20 dBm ([inventory][sats-s2]) |
| Transponder gain | Documented for AO-7 only | 146.1 dB in Mode B `[derived]` from the [AMSAT page][amsat-ao7]'s 50 W EIRP for 3 W out at 2,000 miles. A scanned 1974 guide appears to read 80 W ([satellite review][sats-ao7]), 2.0 dB less `[derived, this note: 10·log₁₀(80/50)]` |
| Pedestal share η; satellite receiver temperature | Assumed | −10 and −20 dB (about −17 dB for AO-7 at an assumed 600 K); 1,000–3,000 K at 145 MHz, 600–1,500 K at 435 MHz |
| Antennas, losses | Assumed | 0 dBi satellite; 0 dBic ground, averaged over a pass; 4 dB other losses |
| Ground system temperature | Assumed | 435 MHz: 225–475 K with a mast-head preamplifier, 890–1,310 K without. 145 MHz: 575–5,075 K |
| Man-made noise | From memory | See [Background noise inputs](#background-noise-inputs) |

The rows without a mast-head preamplifier assume a 4 dB noise figure, which an IC-7100 meets only with its internal preamplifier on: 4–5 dB on, 13–16 dB off `[measured]` (two reports, one unit each; [§1][hw-s1]; [ARRL Lab][qst], [AB4OJ][ab4oj]).

## The omni station is downlink-limited

The transponder re-radiates its own receiver noise. Uplink C/N₀ exceeds downlink C/N₀ by exactly 1/Y, so a station that hears the pedestal above its own noise is uplink-limited and one that does not is downlink-limited `[derived]` ([§3.2][link-s32]).

| Scenario | Y, 0 dBic omni | Y, 12 dBic Yagi |
|---|---|---|
| RS-44-like, η −10 dB, 1,500 km, 300 K | +0.3 dB | +12.3 dB |
| RS-44-like, η −20 dB, 3,000 km, no preamplifier | −22.4 dB | −10.4 dB |
| AO-7 Mode B, documented gain, 3,000 km, 1,500 K | −7.2 dB | +4.8 dB |

All `[derived]`, with η assumed except for AO-7. Only a transponder radiating mostly noise (η near 0 dB) would reverse this at long range `[review inference]`. The only measured Y values are QO-100's: −1.5 dB on an off-focus 95 cm dish described as equivalent to 60 cm, and 6–7 dB on a newer dish of unstated size before the 2019 gain reduction `[measured]` (one observer, 2019; [Estévez][estevez-6228]). Two consequences:

- **Transponder gain does not help an omni station.** Its C/N₀ is set by the watts of output its signal is given.
- **On-board gain reduction is lost in full.** When a strong user makes the AGC (automatic gain control) lower the passband gain by X dB, a downlink-limited station loses X dB; an uplink-limited Yagi station loses nothing until the pedestal sinks below its own noise `[derived]` ([§4.1][link-s4]).

## What a full-power user delivers to an omni antenna

Downlink C/N₀ in dB-Hz at a 0 dBic antenna `[derived]` ([§3.1][link-s31]; [script §5b][out]). The reference user's output is assumed, except AO-7's documented drive point and FO-29's beacon level.

| Class and reference user | Moderate: mast-head preamplifier | Severe: none, or a noisy site |
|---|---|---|
| RS-44, 1 W of 5 W | 48.6 (2,000 km, 300 K) | 35.9 (4,000 km, 1,400 K) |
| AO-7 Mode B, 3 W | 59.8 (2,000 km, 600 K) | 44.6 (4,000 km, 5,000 K) |
| FO-29, 0.1 W | 38.6 (2,000 km, 300 K) | 25.9 (4,000 km, 1,400 K) |
| AO-73 class, 0.1 W of 0.3 W | 45.1 (2,000 km, 600 K) | 32.9 (2,800 km, 5,000 K) |
| XW-3 class, 30 mW of 100 mW | 33.3 (2,000 km, 300 K) | 22.6 (3,200 km, 1,400 K) |

A signal given 10, 20 or 30 dB less output arrives that much lower: 38.6, 28.6 and 18.6 dB-Hz for RS-44 in the moderate case, and 25.9, 15.9 and 5.9 in the severe one.

- **Spread from assumption.** With nobody else transmitting, 70 mW EIRP gives 41.0 dB-Hz end to end at the favourable end of an RS-44-like satellite and 15.4 dB-Hz at the unfavourable end: about 25 dB from range, preamplifier and the unknown gain `[derived]` ([§3.3][link-s33]).
- **Fading is excluded.** Antenna nulls, spin and polarisation can take a further 10–20 dB for seconds at a time, a planning bound no source measured for an omni station `[review inference]` ([note 40][n40]).
- **Not every row has a satellite.** HO-113 (XW-3) is listed inactive, and MO-122, listed live in February 2026, re-entered on 30 November 2026 `[documentation]` ([note 30][n30]).

## The central trade: unnoticed against receivable

### Uplink power equal to the pedestal

Uplink EIRP, in mW, whose power equals the transponder's own noise in 2.4 kHz `[derived]` ([§7][link-s7]; [script §6][out]):

| Uplink band, assumed satellite receiver | 1,000 km | 2,000 km | 3,000 km | 4,000 km |
|---|---|---|---|---|
| 145 MHz, 1,000 K | 3 | 12 | 28 | 50 |
| 145 MHz, 3,000 K | 9 | 37 | 84 | 150 |
| 435 MHz, 600 K | 17 | 67 | 150 | 267 |
| 435 MHz, 1,500 K | 42 | 167 | 375 | 666 |

The satellite temperatures and 0 dBi antenna are assumed; the review gives ±6 dB as a fair uncertainty, and more on a 145 MHz uplink, where the satellite also hears terrestrial interference `[review inference]`. Every worked figure that follows is for a 145 MHz uplink.

- **Ordinary stations are far above it.** 5 W on a 0 dBi omni is 14–31 dB above the pedestal on a 145 MHz uplink and 7–23 dB on 435 MHz `[derived]`. The IC-7100's lowest setting, measured at 1.4 W on 144 MHz and 0.9 W on 432 MHz `[measured]` (one unit; [§12][hw-s12]), is still 14–19 dB above it at 2,000 km on 145 MHz `[derived, this note: 0.99 W EIRP after 1.5 dB of feed loss, against 12–37 mW]`.
- **"Audible" and "visible".** The [WSJT-X guide][wsjtx-guide] puts audibility near −15 dB and waterfall visibility near −26 dB in 2,500 Hz `[documentation]`. For a listener who hears the pedestal these are about 1/30 and 1/400 of the table: 0.4–1.2 mW and 0.03–0.09 mW EIRP at 2,000 km on 145 MHz `[derived]`.
- **The model may be optimistic by 2–13 dB.** One FT4 station's stated power, an assumed antenna gain and the printed +8 to +14 dB reports would put 0 dB at about 60–240 mW EIRP, not 12–37 mW: a caution, not a measurement `[review inference]`.
- **Power taken is negligible.** A pedestal-level signal takes 0.24–2.4 mW of a 1 W, 100 kHz transponder and does not move the AGC `[derived]`.

### What a sub-pedestal signal delivers to an omni station

Total C/N₀ in dB-Hz `[derived]` ([§7][link-s7]; [script §11][out]). The table needs no transponder gain, only ρ and Y; the range of Y at an omni is what rests on the assumed gains.

| Signal relative to pedestal (ρ) | Y = 0 dB | −6 dB | −10 dB | −16 dB | −22 dB |
|---|---|---|---|---|---|
| 0 dB | 30.8 | 26.8 | 23.4 | 17.7 | 11.8 |
| −15 dB (audible limit) | 15.8 | 11.8 | 8.4 | 2.7 | −3.2 |
| −26 dB (visible limit) | 4.8 | 0.8 | −2.6 | −8.3 | −14.2 |

What a receiver needs:

| Reference | C/N₀, dB-Hz | Duration |
|---|---|---|
| Matrix Modem ten-bit word, one copy (32 cells) | 17.4 | 5.12 s |
| Same, two copies (64 cells) | 15.9 | 10.24 s |
| FT4 | 16.5 | 5.0 s |
| FT8 | 13.0 | 12.6 s |
| WSPR | 3.0 | 110.6 s |

The modem rows were computed by the repository-context reviewer from the planner's 26 dB block-energy model for 64 flat cells, which the planner calls provisional and uncalibrated, before losses and reserve ([§6][ctx-s6]). The others are 50 % decode thresholds from the WSJT-X guide `[documentation]`, converted `[derived]` ([§6.4][link-s64]).

Read together `[derived, this note, by subtraction]`:

- **At the audible limit** the omni station gets 15.8 dB-Hz in the best column, 0.1 dB under the two-copy figure, and 2.7 dB-Hz at Y = −16 dB, 13.2 and 14.7 dB under the two modem figures. FT8's threshold is met only at Y = 0 dB.
- **At the visible limit** every column is 11–30 dB under the two-copy figure.
- **At the pedestal** both modem figures are met down to Y = −16 dB and missed at −22 dB.

The comparison is loose. The repository has no table of C/N₀ by profile, the planner's default reserve is 3 dB, and its VHF and UHF presets, budgeted at 20.0 dB-Hz, select words of 30.72 and 143.36 s `[documentation]` ([§3][ctx-rates], [§6][ctx-s6]). The WSJT-X thresholds assume a steady channel: 10 Hz of frequency spread moves the simulated FT8 threshold from −20.8 to −8.6 dB `[modelled]` ([QEX paper][qex]).

### What longer holds or more copies would buy

In principle energy scales with time: ten times the airtime at the same C/N₀ is 10 dB more energy. The modem has the means: holds of 1–32 cells, 1–256 copies in coded MFSK, and long-hold profiles `[documentation]` ([§1][ctx-s1]); its replays recovered a 1.86-day word at −1 and −4 dB-Hz `[measured]` (synthetic replay; [§3][ctx-rates]). Through a satellite three things limit this, none quantified for this modem:

- **Without phase coherence the exchange is worse than one for one.** The planner's one- and two-copy figures differ by 1.5 dB, not 3 dB. In theory, splitting fixed energy over 10, 50 or 200 non-coherently summed cells raises the requirement by 2.1, 4.3 and 6.7 dB `[derived]` ([§2.2][est-s22]).
- **Time is short.** Two stations 2,000 km apart at 45° N share windows of median 11.3 minutes on RS-44 and 3.5 minutes on JO-97 `[derived]` ([§8][sats-s8]). Closing the 13–15 dB shortfall above takes 21–30 times the airtime even at one for one, 2.5–3.6 minutes a word `[derived, this note: 10^1.32 × 10.24 s; 10^1.47 × 5.12 s]`: a lower bound in principle, not a design figure.
- **Fading and residual Doppler act inside the longer word.** Rotation nulls recur every 1–8 s on the fast-spinning satellites `[derived]` ([§4][prop-s4]). The Doppler-corrected RS-44 beacon wandered 200–350 Hz over a pass `[measured]` (two passes; [§6.1][prac-s61]); the modem's disciplined long holds need the carrier within ±0.01 Hz `[documentation]` ([§2][ctx-reach]; notes [40][n40] and [65][n65]).

No review reports a long-hold or many-copy word received through a linear transponder.

## Power sharing and AGC

- **In principle.** With an ideal AGC holding output at PEP, each signal gets PEP times its share of the total input, so a station X dB above the level that just reaches full output lowers every other signal and the pedestal by X dB. On a 5 W transponder at 2,000 km with a 300 K omni receiver, a 100 mW EIRP signal arrives at 31.6 dB-Hz against a 25 W EIRP user and 15.6 dB-Hz against a 1 kW user `[derived]` ([§4.1][link-s4]; [script §8][out]).
- **Known: one measurement.** On QO-100's wideband transponder the beacon's downlink fell 3.45 dB and the noise floor 1.5 dB between idle and busy, and a 5 dB change of input moved the output about 1.5 dB `[measured]` (one geostationary transponder in compression, about three weeks, one receiver; [Estévez 2023][estevez-13933]).
- **Not known.** AGC ranges are documented, 0–29 dB on AO-7 Mode B and 43 dB on FUNcube-1 `[documentation]` ([§3][sats-s3]), but no attack or decay time, threshold or modulation depth for any low-orbit transponder. That an AGC following a voice envelope would modulate other signals at speech rate, by several decibels inside a 160 ms tone, is plausible and unmeasured `[review inference]` ([§4.4][link-s44]). One operator found FO-29 closed to his usual 3–4 W while an MSK144 signal was in the passband `[operator report]` (one pass, 2017).

## Existing weak-signal digital practice

- **FT4, 2020.** Five stations with steerable antennas made about 36 contacts in one RS-44 pass, with computer Doppler control updated every 100–200 ms and "minimum power practicable"; one ran about 0.5 W behind more than 3 dB of loss into a small Yagi pair `[operator report]` ([AMSAT Journal][ft4-journal]; [ANS-152][ans152]; [§6.1][link-s61]).
- **FT8, 2017.** One operator sent FT8 through FO-29 from a fixed uplink below 1 W on a 40° pass and removed the Doppler afterwards: 24 of 33 periods decoded at −4 to −24 dB `[measured]` (one pass); he judged the signal about as strong as the beacon, and that about 5 dB less would probably have worked `[operator report]` ([Estévez][estevez-fo29]; [§3.3][prac-s33]). His antenna is not given; AMSAT's statement on FO-29's licence came in 2026.
- **What this shows, and does not.** Digital modes at well under a watt work through RS-44 with directional antennas and continuous computer tuning, and FT8 and FT4 are routine on QO-100 `[operator report]`. No digital contact through a linear transponder with an omni antenna at either end was found, in a search that was cut short. The nearest data point is an operator who saw his own 2.5 W signal from a portable radio's flexible antenna on the AO-73 downlink `[operator report]` (one pass; [AMSAT-BB][ao73-power]).

## Operating guidelines

- **IARU Region 1** ([VHF Handbook 10.03][iaru-r1]) `[standard]`. Societies accept the satellite sponsor's instructions on power and manner of operating, including its band plan. Users are encouraged not to transmit unless they can monitor their own signal, which a half-duplex IC-7100 cannot do ([note 60][n60]).
- **No stronger than the beacon.** Explicit on QO-100. For FO-29, [ANS-081][ans081] asks for minimum power and a downlink at or below the CW beacon. FUNcube-1 uplinks are limited to 25 W EIRP. The AMSAT pages for RS-44 and AO-7 carry no power rule `[documentation]` ([§5][link-s5]).
- **Band plans inside passbands.** QO-100 gives 10489.540–10489.580 MHz to digital modes up to 500 Hz and 10489.580–10489.650 MHz to those up to 2,700 Hz `[documentation]`. RS-44 has no mode segments; the FT4 group chose 3 kHz starting 2 kHz above the lower edge `[operator report]`.
- **QO-100's other rules** ([AMSAT-DL][qo100-rules]) `[documentation]`. Full duplex is mandatory, and unmanned or automatic stations are allowed only for humanitarian disaster communication, with permission from AMSAT-DL and the national regulator. The satellite is below the horizon from the contiguous United States, and a beacon-level signal would reach a 0 dBi antenna at only about 12 dB-Hz `[derived]` ([§3.4][link-s34]).
- **Low-orbit satellites.** No written AMSAT rule was found on unattended or automatic stations, probe signals below the noise, duty cycle or a numeric ratio to the beacon: "a gap, not a permission" ([§7][refine-s7]). Recorded objections are to duty cycle and power, not to experiment `[operator report]` ([ARRL, 2017][arrl-caution]).

## Regulation, described and not advised

This section paraphrases what the review read and is not legal advice. US text was read at Cornell LII in December 2026; readings against the modem are `[review inference]` ([§8][link-s8]).

| Subject | What the text read says `[standard]` |
|---|---|
| Earth stations | Any amateur station may be one, in segments that include 144–146, 435–438 and 2400–2450 MHz ([97.3][cfr-3], [97.209][cfr-209]) |
| Unspecified codes, public documentation | Specified codes are Baudot, AMTOR, ASCII and publicly documented techniques built on them. Unspecified codes are allowed within 20 kHz on 2 m above 144.1 MHz and 100 kHz on 70 cm, but not with stations in countries lacking an agreement; they must not obscure meaning, and the FCC may stop them or require a convertible record ([97.307][cfr-307], [97.309][cfr-309]) |
| Encoding to obscure meaning | Prohibited ([97.113][cfr-113]); the exceptions found cover space telecommand and telemetry, not messages between two Earth stations. [ITU RR 25.2A][itu-25] bars it between amateur stations of different countries, except control signals between earth command stations and space stations |
| One-way transmissions | Prohibited except listed kinds, among them brief ones to adjust the station or establish contact, telecommand, emergency, bulletins and telemetry ([97.111][cfr-111]). Automatically controlled beacons are confined to segments that exclude the satellite segments ([97.203][cfr-203]) |
| Regular communications | Communications on a regular basis that could reasonably be furnished through other radio services are prohibited (97.113(a)(5); [97.113][cfr-113]). The review does not say how this bears on a paging-like service; it is listed here because the stated aim is one |
| Automatic control | Only for stations specifically designated ([97.109][cfr-109]); the rule for automatically controlled digital stations says it does not apply to an Earth station ([97.221][cfr-221]) |
| Identification | Call sign every ten minutes and at the end, by CW, phone, RTTY in a specified code, or image ([97.119][cfr-119]). An unspecified code is not listed `[review inference]` |
| FO-29's licence | Lists only A1A and J3E on the transponder downlink; AMSAT states that FT8, FT4, PSK31 and Olivia are not permitted `[documentation]` ([ANS-081][ans081]) |

Questions for the operator to settle:

- **Encrypted configurations.** The modem always applies a cipher, with a published key built into the software or a private keyfile `[documentation]`; the "No Encryption" presets correspond to the public key `[review inference]` ([§7][ctx-s7]). The link-budget review's regulatory paragraph was written as if encryption were optional; the repository review, which read the code, says a cipher is always applied. A private key used to hide content falls within the prohibition. Whether the public key satisfies "publicly documented", and whether authentication or keyed addressing counts as obscuring, the texts read do not say. A low-orbit footprint crosses borders, which brings in 25.2A `[review inference]`.
- **Unattended paging.** On the review's reading an Earth station's transmissions need a control operator at a local or remote control point. An addressed and answered page is two-way; an unacknowledged one would have to fit a listed one-way category `[review inference]`.
- **Identification.** Without the Helper a Matrix message carries no call-sign field `[review inference]` ([§7][ctx-s7]). How a station would identify by a listed means is unsettled.

**Not obtained:** the [eCFR][ecfr] text of Part 97 (refused; LII used), the ITU's own text of Article 25 (an unofficial copy of the WRC-03 edition was read), [Ofcom's licence documents][ofcom] (refused), any CEPT document, and any FCC interpretation of "obscuring meaning".

## Background noise inputs

The man-made noise constants in the link-budget script are the reviewer's recollection of Recommendation ITU-R P.372, which could not be opened ([script §3][out]). They give 1,540 to 14,046 K (rural to business) at 145.95 MHz and, by extrapolation, 74 to 679 K at 435.80 MHz, and they underlie the 145 MHz system temperatures. The propagation review obtained the same constants second-hand through an NTIA report, which confirms the 145.9 MHz values; above 200 MHz it uses a different published law, giving 170 to 1,600 K at 435.6 MHz, about 4 dB higher `[modelled]` ([§7.1][prop-s71]). Measurement and model agree at business sites (17.5 against 17.6 dB above thermal at 137.5 MHz) and disagree at quiet residential ones: 3.6 dB measured in 1999 against 13.2 dB modelled ([NTIA TR-02-390][ntia-02]). A 2009 campaign found about 14 dB, interpolated to 145.9 MHz, at "residential" sites near roads and shops `[measured]` `[derived]` (two campaigns, four sites each, one metropolitan area; [§7.1][prop-s71]). The 5,000 K "noisy" rows are one point in a site range of nearly 20 dB ([note 40][n40]).

## What this note does not establish

- **Whether the aims fit.** No measurement stands behind any omni C/N₀ here, and none was found of an omni station's pattern, pass-averaged gain or noise temperature. Receiver sensitivity, gain, AGC threshold and time constants are unknown for RS-44, FO-29, the FUNcube and the CAS/XW satellites, as are RS-44's beacon power and whether its "5 W" is PEP.
- **What the modem needs on this path.** The 15.9 and 17.4 dB-Hz figures come from an uncalibrated model of a flat channel. No threshold exists for a word under satellite fading and residual Doppler, and the energy-against-time arithmetic is stated in principle only.
- **Why the model and the FT4 reports differ** by up to about 13 dB.
- **The law.** No administration but the United States was read at source, and the review's newest status source is 22 March 2026. Whether other satellites' licences restrict emissions as FO-29's does was not found. 47 CFR 97.115 (third-party communications) and 97.303 (sharing on 70 cm) were not read, and the text of 97.109 returned held paragraphs (a) to (d) only.
- **Searches cut short.** Not opened: the AMSAT Journal comparison of omni antennas (May/June 2020) and five AMSAT-BB threads and posts (three on digital modes, one on a noise-floor reference, one on MO-122's beacon level).

## Open questions

1. What is Y at an omni station on RS-44 and on AO-7 Mode B? One recording of the idle passband against the receiver's own noise would replace the assumed η.
2. What C/N₀ does a ten-bit word need on this path, with the fading of [note 40][n40] and the residual of [note 65][n65], and how does it change with copies and hold length?
3. How deep and how fast is AGC pumping on RS-44 under an SSB user, as seen in a 160 ms tone?
4. At what level do other operators notice a narrow constant-amplitude line, and does a visible pedestal-level line count as "not noticeably occupying" the transponder?
5. Can identification by a listed means be reconciled with a signal that others are not meant to hear or see?
6. How do the public-key configuration, keyed addressing and unacknowledged pages stand with the satellite operators, the operator's own administration and others in the footprint?

[link]: reviews/review-link-budget-and-operating-rules.md
[link-s2]: reviews/review-link-budget-and-operating-rules.md#2-link-budget-elements
[link-s31]: reviews/review-link-budget-and-operating-rules.md#31-downlink-by-satellite-class
[link-s32]: reviews/review-link-budget-and-operating-rules.md#32-which-leg-limits
[link-s33]: reviews/review-link-budget-and-operating-rules.md#33-end-to-end-examples-with-nobody-else-transmitting
[link-s34]: reviews/review-link-budget-and-operating-rules.md#34-qo-100-for-comparison
[link-s4]: reviews/review-link-budget-and-operating-rules.md#41-the-mechanism
[link-s44]: reviews/review-link-budget-and-operating-rules.md#44-syllabic-pumping-and-intermodulation
[link-s5]: reviews/review-link-budget-and-operating-rules.md#5-operating-guidelines
[link-s61]: reviews/review-link-budget-and-operating-rules.md#61-ft4-and-ft8-on-leo-transponders
[link-s64]: reviews/review-link-budget-and-operating-rules.md#64-thresholds-for-comparison
[link-s7]: reviews/review-link-budget-and-operating-rules.md#7-not-noticeably-occupying-the-satellite
[link-s8]: reviews/review-link-budget-and-operating-rules.md#8-regulation-described-not-advised
[out]: reviews/scripts/review-link-budget-and-operating-rules-linkbudget.out.txt
[ctx-s1]: reviews/review-matrix-modem-repository-context.md#1-waveform-facts
[ctx-reach]: reviews/review-matrix-modem-repository-context.md#reach-and-grid-of-each-receive-geometry
[ctx-rates]: reviews/review-matrix-modem-repository-context.md#rates-that-have-actually-been-exercised
[ctx-s6]: reviews/review-matrix-modem-repository-context.md#6-link-planner-inputs-and-energy-thresholds
[ctx-s7]: reviews/review-matrix-modem-repository-context.md#7-encryption-and-addressing-under-amateur-rules
[sats-s2]: reviews/review-linear-transponder-satellites.md#2-inventory-linear-transponders-in-orbit-and-not-known-to-be-dead
[sats-s3]: reviews/review-linear-transponder-satellites.md#3-notes-on-each-satellite
[sats-ao7]: reviews/review-linear-transponder-satellites.md#ao-7
[sats-s8]: reviews/review-linear-transponder-satellites.md#8-pass-statistics
[hw-s1]: reviews/review-ic7100-and-station-hardware.md#1-the-radio-as-documented-and-as-measured
[hw-s12]: reviews/review-ic7100-and-station-hardware.md#12-getting-below-the-minimum-power
[prac-s33]: reviews/review-doppler-compensation-practice.md#33-ft4-and-ft8-through-satellites
[prac-s61]: reviews/review-doppler-compensation-practice.md#61-measurements-found
[prop-s4]: reviews/review-propagation-fading-scintillation.md#4-satellite-attitude-antennas-and-rotation-fading
[prop-s71]: reviews/review-propagation-fading-scintillation.md#71-external-noise-on-the-ground
[est-s22]: reviews/review-doppler-estimation-signal-processing.md#22-thresholds
[refine-s7]: reviews/review-orbit-refinement-from-measurements.md#7-low-impact-probing-and-etiquette
[n30]: 30-satellites-and-transponders.md
[n40]: 40-propagation-fading-and-noise.md
[n60]: 60-station-radio-clock-and-control.md
[n65]: 65-receiving-under-residual-doppler.md
[amsat-ao7]: https://www.amsat.org/two-way-satellites/ao-7/
[qst]: https://www.randl.com/rev/icom/ic7100.pdf
[ab4oj]: https://www.qsl.net/ab4oj/icom/ic7100/7100notes.pdf
[estevez-6228]: https://destevez.net/?p=6228
[estevez-13933]: https://destevez.net/?p=13933
[estevez-fo29]: https://destevez.net/2017/11/first-ft8-test-through-fo-29/
[wsjtx-guide]: https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.pdf
[qex]: https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf
[ft4-journal]: https://www.flexradio.com/wp-content/uploads/assets/The-AMSAT-Journal-May-June-2020-FT4.pdf
[ans152]: https://amsat.se/?p=13201
[ao73-power]: https://mail.amsat.org/archives/pipermail/amsat-bb/2013-December/047571.html
[iaru-r1]: https://www.iaru-r1.org/wp-content/uploads/2026/02/VHF_Handbook_V10_03_final.pdf
[ans081]: https://www.amsat.org/ans-081-amsat-news-service-bulletins/
[qo100-rules]: https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines
[arrl-caution]: https://www.arrl.org/news/caution-urged-in-using-high-duty-cycle-digital-modes-on-satellites
[cfr-3]: https://www.law.cornell.edu/cfr/text/47/97.3
[cfr-109]: https://www.law.cornell.edu/cfr/text/47/97.109
[cfr-111]: https://www.law.cornell.edu/cfr/text/47/97.111
[cfr-113]: https://www.law.cornell.edu/cfr/text/47/97.113
[cfr-119]: https://www.law.cornell.edu/cfr/text/47/97.119
[cfr-203]: https://www.law.cornell.edu/cfr/text/47/97.203
[cfr-209]: https://www.law.cornell.edu/cfr/text/47/97.209
[cfr-221]: https://www.law.cornell.edu/cfr/text/47/97.221
[cfr-307]: https://www.law.cornell.edu/cfr/text/47/97.307
[cfr-309]: https://www.law.cornell.edu/cfr/text/47/97.309
[itu-25]: https://lral.lv/oldwww/hp/yl2dx/S25.html
[ecfr]: https://www.ecfr.gov/current/title-47/chapter-I/subchapter-D/part-97
[ofcom]: https://www.ofcom.org.uk/__data/assets/pdf_file/0027/62991/amateur-terms.pdf
[ntia-02]: https://its.ntia.gov/publications/download/TR-02-390.pdf
